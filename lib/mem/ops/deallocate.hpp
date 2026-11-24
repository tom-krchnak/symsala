#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > deallocate( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer )
{
    using Step = Memory::Step< Unit >;

    check_expr( ctx, pointer );
    auto guard = ctx.bool_val( true );
    if ( !pointer.is_bv() )
        return Step::incomplete( guard, "free pointer must be a bitvector" );

    if ( pointer.width() != layout.ptr_bits )
        return Step::incomplete( guard, "invalid free pointer width" );

    const auto address = concrete( pointer );
    if ( !address )
        return Step::incomplete( guard, "symbolic free address" );

    auto &data = memory_data( state );
    if ( const auto fault = data.allocator.deallocate( *address ) )
        return Step::failure( guard, *fault );

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
