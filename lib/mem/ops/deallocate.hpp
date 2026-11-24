#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > deallocate( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &pointer )
{
    using Step = Memory::Step< Unit >;
    check_expr( ctx, pointer );
    auto guard = ctx.bool_val( true );
    if ( !pointer.is_bv() )
        return Step::incomplete( guard, "free pointer must be a bitvector" );

    if ( pointer.width() != layout.ptr_bits )
        return Step::incomplete( guard, "invalid free pointer width" );

    const auto address = concrete( pointer );
    auto &data = memory_data( state );
    if ( !address || data.allocator.is_symbolic() )
    {
        data.allocator.promote( ctx, layout );
        const auto valid = data.allocator.symbolic().deallocate( pointer );
        if ( valid.is_false() )
        {
            return Step::invalid_free( guard,
                "free requires a live heap allocation base" );
        }

        auto step = Step::success( valid, std::move( state ), Unit{} );
        if ( !valid.is_true() )
        {
            step.add( Step::invalid_free( ( !valid ).simplify(),
                "free requires a live heap allocation base" ) );
        }

        return step;
    }

    if ( const auto fault = data.allocator.deallocate( *address ) )
        return Step::failure( guard, *fault );

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
