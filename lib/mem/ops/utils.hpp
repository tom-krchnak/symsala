#pragma once

#include "expr/context.hpp"
#include "mem/memory.hpp"
#include "mem/storage.hpp"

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

        auto disabled = enable.ctx().make( Expr::Op::Not, enable ).simplify();
        step.add_success( std::move( disabled ), std::move( state ), *fallback );
    }

    return step;
}

using Access = util::expected< u64, mem::Error >;

inline Access check_access( const Data &data, TargetLayout layout,
    const Expr &pointer, const AccessSpec &spec, AccessKind kind )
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

    if ( layout.byte_order != ByteOrder::Little )
        return util::unexpected{ Unsupported( "only little-endian layouts are supported" ) };

    if ( !power_of_two( spec.alignment ) )
        return util::unexpected{ Unsupported( "access alignment must be a power of two" ) };

    const auto address = concrete( pointer );
    if ( !address )
        return util::unexpected{ Unsupported( "symbolic memory address" ) };

    if ( *address % spec.alignment )
        return util::unexpected{ Misaligned( "misaligned memory access" ) };

    if ( const auto fault = data.allocator.check_access( *address, spec.byte_extent, kind ) )
        return util::unexpected{ *fault };

    return *address;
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

    if ( const auto fault = data.allocator.check_access(
            *address, *bytes, AccessKind::Write ) )
        return util::unexpected{ *fault };

    return WriteRange{ *address, *bytes };
}

} // namespace sala::sym::mem::ops
