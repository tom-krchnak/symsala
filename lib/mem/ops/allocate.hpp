#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Memory::AllocResult > allocate( Expr::Context &ctx,
    TargetLayout layout, Memory::State &&state, const AllocRequest &request )
{
    using AllocResult = Memory::AllocResult;
    using Step = Memory::Step< AllocResult >;

    using ERR = ErrorResultStep< Step >;

    check_expr( ctx, request.size );
    auto guard = ctx.bool_val( true );
    if ( !request.size.is_bv() || request.size.width() != layout.ptr_bits )
        return ERR::Incomplete( guard, "allocation extent must have pointer width" );

    const auto size = concrete( request.size );
    if ( !size )
        return ERR::Incomplete( guard, "allocation requires a concrete size" );

    auto &data = memory_data( state );
    const auto allocated = data.allocator.allocate( layout, request, *size );
    if ( const auto *incomplete = std::get_if< mem::Incomplete >( &allocated ) )
        return ERR::Failure( guard, *incomplete );

    const auto &allocation = std::get< Allocator::Allocation >( allocated );
    const u64 base = allocation.base;

    if ( request.contents != InitialContents::Uninitialized )
    {
        for ( u64 i = 0; i < *size; ++i )
        {
            auto &byte = data.storage.write( base + i );
            if ( request.contents == InitialContents::Zero )
                byte = u8( 0 );
            else
                byte = ctx.fresh( "memory_byte", ctx.bv_sort( 8 ) );
        }
    }

    return Step::success( guard, std::move( state ),
        AllocResult{ allocation.id, ctx.bv_val( base, layout.ptr_bits ) } );
}

} // namespace sala::sym::mem::ops
