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

    const auto length = extent.simplify();
    const auto bytes = length.numeral_u64();
    if ( !bytes )
    {
        if ( length.is_numeral() )
            return Step::out_of_bounds( guard, "copy extent exceeds address space" );

        return Step::incomplete( guard, "symbolic copy extent" );
    }

    if ( *bytes == 0 )
        return Step::success( guard, std::move( state ), Unit{} );

    const auto dest = concrete( dst );
    const auto source = concrete( src );
    if ( !dest || !source )
        return Step::incomplete( guard, "symbolic copy address" );

    auto &data = memory_data( state );
    const auto &alloc = data.allocator;
    if ( alloc.is_symbolic() )
        return Step::incomplete( guard, "copy with symbolic allocations" );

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
