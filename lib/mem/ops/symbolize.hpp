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
    auto &data = memory_data( state );
    const auto checked = check_write_range( ctx, layout, data, dst, extent );

    if ( !checked.has_value() )
        return Step::failure( guard, checked.error() );

    const auto range = checked.value();
    for ( u64 i = 0; i < range.bytes; ++i )
    {
        auto fresh = ctx.fresh( "memory_byte", ctx.bv_sort( 8 ) );
        data.storage.write( range.address + i, std::move( fresh ) );
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
