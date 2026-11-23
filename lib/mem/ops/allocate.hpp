#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"

#include <algorithm>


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

    if ( !power_of_two( request.alignment ) )
        return ERR::Incomplete( guard, "allocation requires power of two alignment" );

    auto &data = memory_data( state );
    const u64 remainder = data.next_address % request.alignment;
    const u64 padding = remainder == 0 ? 0 : request.alignment - remainder;
    const u64 reserved = std::max< u64 >( *size, 1 );

    if ( data.next_address == 0 || padding > layout.max() - data.next_address
            || reserved - 1 > layout.max() - ( data.next_address + padding )
            || data.next_object == std::numeric_limits< u64 >::max() )
        return ERR::ResourceLimit( guard, "memory address space exhausted" );

    const u64 base = data.next_address + padding;
    const auto id = data.next_object++;
    data.next_address = reserved > layout.max() - base ? 0 : base + reserved;
    data.objects.push_back( Object{ id, base, *size, request.duration,
        request.scope, request.permissions } );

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
        AllocResult{ id, ctx.bv_val( base, layout.ptr_bits ) } );
}

} // namespace sala::sym::mem::ops
