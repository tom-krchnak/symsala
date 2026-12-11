#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > copy( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &dst, const Expr &src,
    const Expr &extent, OverlapPolicy overlap )
{
    using Step = Memory::Step< Unit >;

    check_expr( ctx, dst );
    check_expr( ctx, src );
    check_expr( ctx, extent );
    auto guard = ctx.bool_val( true );

    if ( !dst.is_bv() || !src.is_bv() )
        return Step::incomplete( guard, "copy pointers must be bitvectors" );

    if ( dst.width() != layout.ptr_bits || src.width() != layout.ptr_bits )
        return Step::incomplete( guard, "invalid copy pointer width" );

    if ( !extent.is_bv() )
        return Step::incomplete( guard, "copy extent must be a bitvector" );

    const auto dest = concrete( dst );
    const auto source = concrete( src );
    const auto bytes = concrete( extent );
    const auto &view = memory_data( std::as_const( state ) );

    if ( !dest || !source || !bytes || view.allocator.is_symbolic() )
    {
        auto destination = check_bulk_range( ctx, layout, view, dst, extent, AccessKind::Write );
        auto source_access = check_bulk_range( ctx, layout, view, src, extent, AccessKind::Read );
        ASSERT( destination.has_value() && source_access.has_value() );

        auto access = std::move( destination.value() );
        for ( auto fault : source_access.value().faults )
        {
            fault.guard = access.valid && fault.guard;
            access.faults.push_back( std::move( fault ) );
        }

        access.valid = ( access.valid && source_access.value().valid ).simplify();

        if ( overlap == OverlapPolicy::Disallow )
        {
            const auto maximum = std::max( layout.ptr_bits, extent.width() );
            ASSERT( maximum < std::numeric_limits< u32 >::max() );

            const auto bits = maximum + 1;
            const auto d = zext( dst, bits - layout.ptr_bits );
            const auto s = zext( src, bits - layout.ptr_bits );
            const auto length = zext( extent, bits - extent.width() );
            const auto distance = ite( uge( d, s ), d - s, s - d );
            const auto intersects = ult( distance, length );

            access.faults.push_back( { access.valid && intersects,
                OverlappingCopy( "overlapping copy" ) } );
            access.valid = ( access.valid && !intersects ).simplify();
        }

        return update_bulk( std::move( state ), access, extent,
            [ & ]( ByteStorage &storage )
            {
                const bool use_concrete = !storage.is_array() && dest && source
                    && bytes && *bytes && *bytes <= ByteStorage::max_concrete_bytes
                    && *bytes - 1 <= layout.max() - *dest
                    && *bytes - 1 <= layout.max() - *source;

                if ( use_concrete )
                    storage.copy( *dest, *source, *bytes );
                else
                {
                    storage.promote();
                    storage.array().copy( dst, src, extent );
                }
            } );
    }

    if ( *bytes == 0 )
        return Step::success( guard, std::move( state ), Unit{} );

    auto &data = memory_data( state );
    const auto &alloc = data.allocator;

    if ( const auto fault = alloc.check_access( *dest, *bytes, AccessKind::Write ) )
        return Step::failure( guard, *fault );
    if ( const auto fault = alloc.check_access( *source, *bytes, AccessKind::Read ) )
        return Step::failure( guard, *fault );

    const bool intersects = *dest < *source
        ? *source - *dest < *bytes
        : *dest - *source < *bytes;
    if ( overlap == OverlapPolicy::Disallow && intersects )
        return Step::overlapping_copy( guard, "overlapping copy" );

    data.storage.copy( *dest, *source, *bytes );
    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
