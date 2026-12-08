#pragma once

#include "expr/context.hpp"
#include "mem/memory.hpp"
#include "mem/data.hpp"
#include "mem/ops/page_window.hpp"

#include <algorithm>
#include <limits>

namespace sala::sym::mem::ops
{

inline bool power_of_two( u64 value )
{
    return value && !( value & ( value - 1 ) );
}

inline void check_expr( Expr::Context &ctx, const Expr &value )
{
    ASSERT( value.valid(), "invalid expression" );
    ASSERT( &value.ctx() == &ctx, "expression from different context" );
}

inline opt< u64 > concrete( const Expr &value )
{
    if ( value.is_numeral() )
        return value.numeral_u64();

    return value.simplify().numeral_u64();
}

template< typename T >
inline Memory::Step< T > disabled_or_failure( State &&state,
    const Expr &enable, Error error, opt< T > fallback = {} )
{
    auto step = Memory::Step< T >::failure( enable, std::move( error ) );
    if ( !enable.is_true() )
    {
        ASSERT( fallback.has_value(), "conditional failure needs a disabled result" );

        auto disabled = ( !enable ).simplify();
        step.add_success( std::move( disabled ), std::move( state ), *fallback );
    }

    return step;
}

struct ScalarAccess
{
    opt< u64 > address;
    AllocationAccess allocation;
    opt< PageWindow > window = {};
    opt< ObjectRange > object = {};
};

using Access = util::expected< ScalarAccess, mem::Error >;

template< typename T >
inline Memory::Step< T > guard_access( Memory::Step< T > step,
    const AllocationAccess &access, const Expr &enable )
{
    if ( access.valid.is_true() )
        return step;

    using Step = Memory::Step< T >;
    using Outcome = Step::Outcome;

    const auto permitted = !enable || access.valid;
    opt< Step > result;

    auto add = [ & ]( Outcome outcome )
    {
        outcome.guard = outcome.guard.simplify();
        if ( outcome.guard.is_false() )
            return;
        if ( result )
            result->add( std::move( outcome ) );
        else
            result.emplace( std::move( outcome ) );
    };

    for ( u64 i = 0; i < step.size(); ++i )
    {
        step[ i ].guard = step[ i ].guard && permitted;
        add( std::move( step[ i ] ) );
    }

    for ( const auto &fault : access.faults )
        add( Outcome{ enable && fault.guard, fault.error } );

    ASSERT( result.has_value(), "allocation guards must cover the access" );
    return std::move( *result );
}

inline Access check_access( const Data &data, TargetLayout layout,
    const Expr &pointer, const AccessSpec &spec, AccessKind kind, view< Expr > path )
{
    if ( !pointer.is_bv() )
        return util::unexpected{ Unsupported( "pointer must be a bitvector" ) };

    if ( pointer.width() != layout.ptr_bits )
        return util::unexpected{ Unsupported( "invalid pointer width" ) };

    if ( spec.kind != kind )
        return util::unexpected{ Unsupported( "access kind does not match the operation" ) };

    if ( spec.value_bits == 0 || spec.byte_extent == 0 )
        return util::unexpected{ InvalidAccess( "empty scalar memory access" ) };

    if ( spec.value_bits > std::numeric_limits< u32 >::max() )
        return util::unexpected{
            Unsupported( "memory access width exceeds the expression limit" ) };

    if ( spec.sub_byte == SubBytePolicy::LowBit )
    {
        if ( spec.value_bits != 1 || spec.byte_extent != 1 )
            return util::unexpected{
                Unsupported( "low-bit accesses require one bit in one byte" ) };
    }
    else if ( spec.sub_byte == SubBytePolicy::ByteMultiple )
    {
        if ( spec.value_bits % 8 )
            return util::unexpected{
                Unsupported( "access width must be a multiple of eight" ) };

        if ( spec.byte_extent != spec.value_bits / 8 )
            return util::unexpected{
                Unsupported( "byte extent does not match the access width" ) };
    }
    else
        return util::unexpected{ Unsupported( "unsupported sub-byte policy" ) };

    if ( spec.byte_order != ByteOrder::TargetDefault && spec.byte_order != ByteOrder::Little )
        return util::unexpected{ Unsupported( "only little-endian accesses are supported" ) };

    if ( !power_of_two( spec.alignment ) )
        return util::unexpected{ Unsupported( "access alignment must be a power of two" ) };

    auto address = pointer.numeral_u64();
    opt< PageWindow > window;
    if ( !address )
    {
        const auto start = pointer.simplify();
        address = start.numeral_u64();

        const bool should_probe_window = !address && ( !data.storage.is_array()
            || ( data.allocator.is_concrete() && spec.alignment == 1 ) );
        if ( should_probe_window )
            window = PageWindow::find( start, spec.byte_extent );
    }

    if ( address && *address % spec.alignment )
        return util::unexpected{ Misaligned( "misaligned memory access" ) };

    auto &ctx = pointer.ctx();
    auto &alloc = data.allocator;

    if ( address && alloc.is_concrete() )
    {
        if ( const auto fault = alloc.check_access( *address, spec.byte_extent, kind ) )
            return util::unexpected{ *fault };

        return ScalarAccess{ address, { ctx.TRUE, {} } };
    }

    const bool window_permitted = window && alloc.is_concrete() && spec.alignment == 1
        && !alloc.check_access( window->first(), window->span(), kind );
    if ( window_permitted )
        return ScalarAccess{ {}, { ctx.TRUE, {} }, std::move( window ) };

    const bool prove_object = !address && !window && !data.storage.is_array()
        && alloc.is_concrete() && spec.alignment == 1;
    if ( prove_object )
    {
        opt< ObjectRange > object = ObjectRange::find(
            alloc, pointer, spec.byte_extent, kind, path );
        if ( object )
            return ScalarAccess{ {}, { ctx.TRUE, {} }, {}, std::move( object ) };
    }

    auto allocation = [ & ]()
    {
        if ( alloc.is_symbolic() )
            return alloc.symbolic().check_access( pointer, spec.byte_extent, kind );

        auto view = alloc;
        view.promote( ctx, layout );

        return view.symbolic().check_access( pointer, spec.byte_extent, kind );
    }();

    if ( !address && spec.alignment != 1 )
    {
        const auto mask = ctx.bv_val( spec.alignment - 1, layout.ptr_bits );
        const auto zero = ctx.bv_zero( layout.ptr_bits );
        const auto aligned = ( ( pointer & mask ) == zero ).simplify();

        allocation.valid = ( aligned && allocation.valid ).simplify();

        for ( auto &fault : allocation.faults )
            fault.guard = ( aligned && fault.guard ).simplify();

        allocation.faults.push_back( { ( !aligned ).simplify(),
            Misaligned( "misaligned memory access" ) } );
    }

    return ScalarAccess{ address, std::move( allocation ), std::move( window ) };
}

using BulkAccess = util::expected< AllocationAccess, mem::Error >;

inline BulkAccess check_bulk_range( Expr::Context &ctx, TargetLayout layout,
    const Data &data, const Expr &pointer, const Expr &extent, AccessKind kind )
{
    check_expr( ctx, pointer );
    check_expr( ctx, extent );

    if ( !pointer.is_bv() || pointer.width() != layout.ptr_bits )
        return util::unexpected{ Unsupported( "invalid range pointer width or sort" ) };
    if ( !extent.is_bv() )
        return util::unexpected{ Unsupported( "range extent must be a bitvector" ) };

    if ( data.allocator.is_symbolic() )
        return data.allocator.symbolic().check_access( pointer, extent, kind );

    auto view = data.allocator;
    view.promote( ctx, layout );

    return view.symbolic().check_access( pointer, extent, kind );
}

// Keep a distinct unchanged zero-length arm. Only the nonempty successful arm
// receives the update; allocation guards exclude every failed range.
template< typename Update >
inline Memory::Step< Unit > update_bulk( State &&state,
    const AllocationAccess &access, const Expr &extent, Update update )
{
    using Step = Memory::Step< Unit >;
    auto &ctx = extent.ctx();

    const auto enabled = ( extent != ctx.bv_zero( extent.width() ) ).simplify();
    if ( enabled.is_false() )
        return Step::success( ctx.TRUE, std::move( state ), Unit{} );

    if ( enabled.is_true() && access.valid.is_false() )
        return guard_access( Step::success( ctx.TRUE, State( state ), Unit{} ), access, enabled );

    State empty;
    if ( !enabled.is_true() )
        empty = state;

    if ( !access.valid.is_false() )
        update( memory_data( state ).storage );

    auto step = Step::success( enabled, std::move( state ), Unit{} );
    if ( !enabled.is_true() )
        step.add_success( ( !enabled ).simplify(), std::move( empty ), Unit{} );

    return guard_access( std::move( step ), access, enabled );
}

struct WriteRange
{
    u64 address;
    u64 bytes;
};

using RangeAccess = util::expected< WriteRange, mem::Error >;

inline RangeAccess check_write_range( Expr::Context &ctx, TargetLayout layout,
    const Data &data, const Expr &dst, const Expr &extent )
{
    check_expr( ctx, dst );
    check_expr( ctx, extent );
    if ( !dst.is_bv() )
        return util::unexpected{ Unsupported( "range pointer must be a bitvector" ) };

    if ( dst.width() != layout.ptr_bits )
        return util::unexpected{ Unsupported( "invalid range pointer width" ) };

    if ( !extent.is_bv() )
        return util::unexpected{ Unsupported( "range extent must be a bitvector" ) };

    const auto length = extent.simplify();
    const auto bytes = length.numeral_u64();
    if ( !bytes )
    {
        if ( length.is_numeral() )
            return util::unexpected{ OutOfBounds( "range extent exceeds address space" ) };

        return util::unexpected{ Unsupported( "symbolic range extent" ) };
    }

    if ( *bytes == 0 )
        return WriteRange{ 0, 0 };

    const auto address = concrete( dst );
    if ( !address )
        return util::unexpected{ Unsupported( "symbolic range address" ) };

    if ( data.allocator.is_symbolic() )
        return util::unexpected{ Unsupported( "range access with symbolic allocations" ) };

    if ( const auto fault = data.allocator.check_access(
            *address, *bytes, AccessKind::Write ) )
        return util::unexpected{ *fault };

    return WriteRange{ *address, *bytes };
}

} // namespace sala::sym::mem::ops
