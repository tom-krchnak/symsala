#pragma once

#include "mem/fixture/symbolic_pointer.hpp"

#include <algorithm>
#include <type_traits>


namespace sala::sym::test
{

struct SymbolicBulkFixture : SymbolicPointerFixture
{
    using SymbolicPointerFixture::SymbolicPointerFixture;

    mem::StorageByte byte_at( const mem::State &source, const Expr &index )
    {
        auto copy = memory.fork( source );
        return storage( copy ).read( index );
    }

    template< typename T, typename Check >
    void check_successes( const mem::Memory::Step< T > &step, Check check )
    {
        check_partition( step );

        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( !step[ i ].is_success() )
                continue;

            path.push_back( step[ i ].guard );
            if constexpr ( std::is_same_v< T, Unit > )
                check( step[ i ].state() );
            else
                check( step[ i ].state(), step[ i ].value() );
            path.pop_back();
        }
    }

    Expr nonempty_fits( const Expr &address, const Expr &length,
        const Expr &base, u64 bytes )
    {
        const auto bits = std::max( address.width(), length.width() ) + 1;
        const auto at = zext( address, bits - address.width() );
        const auto begin = zext( base, bits - base.width() );
        const auto size = zext( length, bits - length.width() );

        return inside( address, base, bytes )
            && ule( size, ctx.bv_val( bytes, bits ) - ( at - begin ) );
    }
};

} // namespace sala::sym::test
