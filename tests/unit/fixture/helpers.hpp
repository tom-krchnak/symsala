#pragma once

#include "framework.hpp"
#include "core/layout.hpp"
#include "core/statistics.hpp"

#include <string_view>


namespace sala::sym::test
{

inline u64 pointer_bytes( u32 bits )
{
    ASSERT( bits == 32 || bits == 64 );
    return bits / 8;
}

template< typename Callback >
void for_pointer_widths( Callback &&callback )
{
    for ( const u32 bits : { 32u, 64u } )
        subtest( std::to_string( bits ), [ & ] { callback( bits ); } );
}

inline Expr symbolic_pointer( Expr::Context &ctx, TargetLayout layout,
    std::string_view name = "address" )
{
    return ctx.fresh( name, ctx.bv_sort( layout.ptr_bits ) );
}

inline Expr bv_power_of_two( Expr::Context &ctx, u32 bit, u32 width )
{
    ASSERT( bit < width );
    return shl( ctx.bv_one( width ), ctx.bv_val( bit, width ) );
}

inline constexpr u64 statistics_count( u64 count )
{
    return Statistics::enabled
        ? count
        : 0;
}

} // namespace sala::sym::test
