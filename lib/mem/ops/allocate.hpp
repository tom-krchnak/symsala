#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Allocation > allocate( Expr::Context &ctx,
    TargetLayout layout, State &&state, const AllocRequest &request )
{
    using AllocResult = Allocation;
    using Step = Memory::Step< AllocResult >;

    check_expr( ctx, request.size );
    auto guard = ctx.bool_val( true );
    if ( !request.size.is_bv() || request.size.width() != layout.ptr_bits )
        return Step::incomplete( guard, "allocation extent must have pointer width" );

    const auto size = concrete( request.size );
    if ( !size )
        return Step::incomplete( guard, "allocation requires a concrete size" );

    auto &data = memory_data( state );
    const auto allocated = data.allocator.allocate( layout, request, *size );
    if ( !allocated.has_value() )
        return Step::failure( guard, allocated.error() );

    const auto &allocation = allocated.value();
    const u64 base = allocation.base;

    if ( request.contents != InitialContents::Uninitialized )
    {
        for ( u64 i = 0; i < *size; ++i )
        {
            if ( request.contents == InitialContents::Zero )
            {
                data.storage.write( base + i, u8( 0 ) );
            }
            else
            {
                auto byte = ctx.fresh( "memory_byte", ctx.bv_sort( 8 ) );
                data.storage.write( base + i, std::move( byte ) );
            }
        }
    }

    return Step::success( guard, std::move( state ),
        AllocResult{ allocation.id, ctx.bv_val( base, layout.ptr_bits ) } );
}

} // namespace sala::sym::mem::ops
