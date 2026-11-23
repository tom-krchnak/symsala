#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > symbolize( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &dst, const Expr &extent )
{
    using Step = Memory::Step< Unit >;
    using ERR = ErrorResultStep< Step >;

    auto guard = ctx.bool_val( true );
    auto &data = memory_data( state );
    const auto checked = check_write_range( ctx, layout, data, dst, extent );

    if ( const auto *fault = std::get_if< mem::Fault >( &checked ) )
        return ERR::Failure( guard, *fault );

    if ( const auto *error = std::get_if< mem::Incomplete >( &checked ) )
        return ERR::Failure( guard, *error );

    const auto range = std::get< WriteRange >( checked );
    for ( u64 i = 0; i < range.bytes; ++i )
    {
        auto fresh = ctx.fresh( "memory_byte", ctx.bv_sort( 8 ) );
        data.storage.write( range.address + i ) = fresh;
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
