#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > deallocate( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer )
{
    using Step = Memory::Step< Unit >;
    using ERR = ErrorResultStep< Step >;

    check_expr( ctx, pointer );
    auto guard = ctx.bool_val( true );
    if ( !pointer.is_bv() )
        return ERR::Incomplete( guard, "free pointer must be a bitvector" );

    if ( pointer.width() != layout.ptr_bits )
        return ERR::Incomplete( guard, "invalid free pointer width" );

    const auto address = concrete( pointer );
    if ( !address )
        return ERR::Incomplete( guard, "symbolic free address" );

    auto &data = memory_data( state );
    if ( const auto fault = data.allocator.deallocate( *address ) )
        return ERR::Failure( guard, *fault );

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
