#pragma once

#include "mem/ops/utils.hpp"
#include "mem/ops/reallocate_symbolic.hpp"
#include "expr/context.hpp"

#include <algorithm>


namespace sala::sym::mem::ops
{

inline Memory::Step< Expr > reallocate( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &pointer, const Expr &extent )
{
    using Step = Memory::Step< Expr >;

    check_expr( ctx, pointer );
    check_expr( ctx, extent );
    auto guard = ctx.bool_val( true );
    if ( !pointer.is_bv() )
        return Step::incomplete( guard, "realloc pointer must be a bitvector" );

    if ( pointer.width() != layout.ptr_bits )
        return Step::incomplete( guard, "invalid realloc pointer width" );

    if ( !extent.is_bv() )
        return Step::incomplete( guard, "realloc extent must be a bitvector" );

    const auto address = concrete( pointer );
    const auto size = concrete( extent );
    if ( !address || !size || memory_data( std::as_const( state ) ).allocator.is_symbolic() )
        return reallocate_symbolic( ctx, layout, std::move( state ), pointer, extent );

    auto &data = memory_data( state );

    u64 old_size = 0;
    if ( *address != 0 )
    {
        const auto *old = data.allocator.find( *address );
        if ( !old )
            return Step::invalid_free( guard, "realloc requires an allocation base" );

        if ( old->base != *address )
            return Step::invalid_free( guard, "cannot realloc an interior pointer" );

        if ( old->duration != StorageDuration::Heap )
            return Step::invalid_free( guard, "only heap allocations can be reallocated" );

        if ( !old->live )
            return Step::invalid_free( guard, "cannot realloc a retired allocation" );

        old_size = old->size;
    }

    if ( *size == 0 )
    {
        const auto fault = data.allocator.deallocate( *address );
        ASSERT( !fault, "validated realloc target cannot be freed" );

        return Step::success( guard, std::move( state ),
            ctx.bv_zero( layout.ptr_bits ) );
    }

    const auto allocated = data.allocator.allocate( layout, AllocRequest{}, *size );
    if ( !allocated.has_value() )
        return Step::failure( guard, allocated.error() );

    const auto &allocation = allocated.value();
    data.storage.copy( allocation.base, *address, std::min( old_size, *size ) );
    if ( *address != 0 )
    {
        const auto fault = data.allocator.deallocate( *address );
        ASSERT( !fault, "validated realloc target cannot be freed" );
    }

    return Step::success( guard, std::move( state ),
        ctx.bv_val( allocation.base, layout.ptr_bits ) );
}

} // namespace sala::sym::mem::ops
