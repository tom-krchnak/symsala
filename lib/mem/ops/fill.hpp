#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > fill( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &dst, const Expr &value, const Expr &extent )
{
    using Step = Memory::Step< Unit >;
    check_expr( ctx, value );
    auto guard = ctx.bool_val( true );
    if ( !value.is_bv() || value.width() != 8 )
        return Step::incomplete( guard, "fill value must be an 8-bit bitvector" );

    check_expr( ctx, dst );
    check_expr( ctx, extent );

    const auto &view = memory_data( std::as_const( state ) );

    if ( !concrete( dst ) || !concrete( extent ) || view.allocator.is_symbolic() )
    {
        const auto checked = check_bulk_range( ctx, layout, view, dst, extent, AccessKind::Write );
        if ( !checked.has_value() )
            return Step::failure( guard, checked.error() );

        return update_bulk( std::move( state ), checked.value(), extent,
            [ & ]( ByteStorage &storage )
            {
                storage.promote();
                storage.array().fill( dst, extent, { value, ctx.TRUE } );
            } );
    }

    auto &data = memory_data( state );
    const auto checked = check_write_range( ctx, layout, data, dst, extent );

    if ( !checked.has_value() )
        return Step::failure( guard, checked.error() );

    const auto range = checked.value();
    if ( range.bytes == 0 )
        return Step::success( guard, std::move( state ), Unit{} );

    const auto byte = value.simplify();
    const auto native = byte.numeral_u64();
    for ( u64 i = 0; i < range.bytes; ++i )
    {
        if ( native )
            data.storage.write( range.address + i, static_cast< u8 >( *native ) );
        else
            data.storage.write( range.address + i, byte );
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
