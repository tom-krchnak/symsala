#pragma once

#include "mem/step.hpp"
#include "mem/storage.hpp"

#include <limits>

namespace sala::sym::mem::ops
{

inline bool power_of_two( u64 value )
{
    return value && !( value & ( value - 1 ) );
}

inline void check_expr( Expr::Context &ctx, const Expr &value )
{
    ASSERT( value.valid(), "invalid expression" );
    ASSERT( &value.ctx() == &ctx, "expression from different context" );
}

inline opt< u64 > concrete( const Expr &value )
{
    return value.simplify().numeral_u64();
}

using Access = std::variant< u64, mem::Fault, mem::Incomplete >;

inline Access check_access( const Data &data, TargetLayout layout,
    const Expr &pointer, const AccessSpec &spec, AccessKind kind )
{
    using ERR = ErrorResult;

    if ( !pointer.is_bv() )
        return ERR::Incomplete( "pointer must be a bitvector" );

    if ( pointer.width() != layout.ptr_bits )
        return ERR::Incomplete( "invalid pointer width" );

    if ( spec.kind != kind )
        return ERR::Incomplete( "access kind does not match the operation" );

    if ( spec.value_bits == 0 )
        return ERR::Incomplete( "zero-width memory access" );

    if ( spec.value_bits > std::numeric_limits< u32 >::max() )
        return ERR::Incomplete( "memory access width exceeds the expression limit" );

    if ( spec.value_bits % 8 )
        return ERR::Incomplete( "only whole-byte accesses are supported" );

    if ( spec.byte_extent != spec.value_bits / 8 )
        return ERR::Incomplete( "byte extent does not match the access width" );

    if ( spec.sub_byte != SubBytePolicy::ByteMultiple )
        return ERR::Incomplete( "sub-byte accesses are not supported" );

    if ( spec.byte_order != ByteOrder::TargetDefault && spec.byte_order != ByteOrder::Little )
        return ERR::Incomplete( "only little-endian accesses are supported" );

    if ( layout.byte_order != ByteOrder::Little )
        return ERR::Incomplete( "only little-endian layouts are supported" );

    if ( !power_of_two( spec.alignment ) )
        return ERR::Incomplete( "access alignment must be a power of two" );

    const auto address = concrete( pointer );
    if ( !address )
        return ERR::Incomplete( "symbolic memory address" );

    if ( *address == 0 )
        return ERR::InvalidAccess( "null memory access" );

    if ( *address % spec.alignment )
        return ERR::Misaligned( "misaligned memory access" );

    for ( const auto &object : data.objects )
    {
        if ( *address < object.base )
            continue;
        if ( *address - object.base >= object.size )
            continue;

        if ( spec.byte_extent > object.size - ( *address - object.base ) )
            return ERR::OutOfBounds( "access crosses allocation boundary" );

        if ( kind == AccessKind::Read ? !object.permissions.read : !object.permissions.write )
            return ERR::PermissionDenied( "memory permission denied" );

        return *address;
    }

    return ERR::InvalidAccess( "address does not belong to an allocation" );
}

} // namespace sala::sym::mem::ops
