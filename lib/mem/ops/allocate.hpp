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
    auto &data = memory_data( state );
    if ( !size || data.allocator.is_symbolic() )
    {
        data.allocator.promote( ctx, layout );
        const auto allocated = data.allocator.symbolic().allocate( request );
        if ( !allocated.has_value() )
            return Step::failure( guard, allocated.error() );

        const auto &placement = allocated.value();
        if ( request.contents == InitialContents::Zero )
        {
            data.storage.promote();
            data.storage.array().fill(
                placement.base, request.size, { ctx.bv_zero( 8 ), ctx.TRUE } );
        }
        else if ( request.contents == InitialContents::Symbolic )
        {
            data.storage.promote();
            data.storage.array().symbolize( placement.base, request.size );
        }

        auto step = Step::success( placement.guard, std::move( state ),
            AllocResult{ placement.object, placement.base } );

        if ( !placement.guard.is_true() )
        {
            step.add( Step::resource_limit( ( !placement.guard ).simplify(),
                "allocation size exceeds address space" ) );
        }

        return step;
    }

    const auto allocated = data.allocator.allocate( layout, request, *size );
    if ( !allocated.has_value() )
        return Step::failure( guard, allocated.error() );

    const auto &allocation = allocated.value();
    const u64 base = allocation.base;

    if ( request.contents != InitialContents::Uninitialized
            && ( *size > ByteStorage::max_concrete_bytes || data.storage.is_array() ) )
    {
        data.storage.promote();
        const auto address = ctx.bv_val( base, layout.ptr_bits );
        if ( request.contents == InitialContents::Zero )
        {
            data.storage.array().fill( address, request.size,
                { ctx.bv_zero( 8 ), ctx.TRUE } );
        }
        else
            data.storage.array().symbolize( address, request.size );
    }
    else if ( request.contents != InitialContents::Uninitialized )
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
