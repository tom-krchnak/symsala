#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"

#include <algorithm>


namespace sala::sym::mem::ops
{

inline Memory::Step< Expr > reallocate( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer, const Expr &extent )
{
    using Step = Memory::Step< Expr >;
    using ERR = ErrorResultStep< Step >;

    check_expr( ctx, pointer );
    check_expr( ctx, extent );
    auto guard = ctx.bool_val( true );
    if ( !pointer.is_bv() )
        return ERR::Incomplete( guard, "realloc pointer must be a bitvector" );

    if ( pointer.width() != layout.ptr_bits )
        return ERR::Incomplete( guard, "invalid realloc pointer width" );

    if ( !extent.is_bv() )
        return ERR::Incomplete( guard, "realloc extent must be a bitvector" );

    const auto address = concrete( pointer );
    if ( !address )
        return ERR::Incomplete( guard, "symbolic realloc address" );

    auto &data = memory_data( state );
    u64 old_size = 0;
    if ( *address != 0 )
    {
        const auto *old = data.allocator.find( *address );
        if ( !old )
            return ERR::InvalidFree( guard, "realloc requires an allocation base" );

        if ( old->base != *address )
            return ERR::InvalidFree( guard, "cannot realloc an interior pointer" );

        if ( old->duration != StorageDuration::Heap )
            return ERR::InvalidFree( guard, "only heap allocations can be reallocated" );

        if ( !old->live )
            return ERR::InvalidFree( guard, "cannot realloc a retired allocation" );

        old_size = old->size;
    }

    const auto length = extent.simplify();
    const auto size = length.numeral_u64();
    if ( !size )
    {
        if ( length.is_numeral() )
            return ERR::ResourceLimit( guard, "reallocation extent exceeds 64 bits" );

        return ERR::Incomplete( guard, "symbolic realloc extent" );
    }

    if ( *size == 0 )
    {
        const auto fault = data.allocator.deallocate( *address );
        ASSERT( !fault, "validated realloc target cannot be freed" );

        return Step::success( guard, std::move( state ), ctx.bv_val( 0, layout.ptr_bits ) );
    }

    const auto allocated = data.allocator.allocate( layout, AllocRequest{}, *size );
    if ( const auto *error = std::get_if< mem::Incomplete >( &allocated ) )
        return ERR::Failure( guard, *error );

    const auto &allocation = std::get< Allocator::Allocation >( allocated );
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
