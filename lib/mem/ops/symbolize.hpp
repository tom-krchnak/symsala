#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > symbolize( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &dst, const Expr &extent )
{
    using Step = Memory::Step< Unit >;
    auto guard = ctx.bool_val( true );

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
                storage.array().symbolize( dst, extent );
            } );
    }

    auto &data = memory_data( state );
    const auto checked = check_write_range( ctx, layout, data, dst, extent );

    if ( !checked.has_value() )
        return Step::failure( guard, checked.error() );

    const auto range = checked.value();
    if ( range.bytes > ByteStorage::max_concrete_bytes || data.storage.is_array() )
    {
        data.storage.promote();
        data.storage.array().symbolize( dst, extent );
    }
    else
    {
        for ( u64 i = 0; i < range.bytes; ++i )
        {
            auto fresh = ctx.fresh( "memory_byte", ctx.bv_sort( 8 ) );
            data.storage.write( range.address + i, std::move( fresh ) );
        }
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
