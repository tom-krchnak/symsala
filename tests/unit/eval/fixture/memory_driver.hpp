#pragma once

#include "framework.hpp"
#include "exec/mem/memory.hpp"

namespace sala::sym::test
{

struct MemoryDriver : exec::MemoryAccess
{
    using MemoryAccess::MemoryAccess;
    using MemoryAccess::load;
    using MemoryAccess::store;

    template< typename T >
    static T value( exec::MemoryOutcomes< T > arms )
    {
        SYMSALA_CHECK_EQUAL( arms.size(), 1u );
        auto &result = arms.front().result;
        if ( !result.has_value() )
        {
            auto visitor = []( const auto &error ) { return error.reason; };
            throw ERROR( std::visit( visitor, result.error() ) );
        }

        return std::move( result.value() );
    }

    Expr allocate( exec::State &state, const mem::AllocRequest &request )
    {
        return value( MemoryAccess::allocate( state, request ) ).base;
    }

    void deallocate( exec::State &state, const Expr &address )
    {
        value( MemoryAccess::deallocate( state, address ) );
    }

    void copy( exec::State &state, const Expr &dst, const Expr &src,
        const Expr &extent, mem::OverlapPolicy overlap )
    {
        value( MemoryAccess::copy( state, dst, src, extent, overlap ) );
    }

    void fill( exec::State &state, const Expr &dst, const Expr &expr, const Expr &extent )
    {
        value( MemoryAccess::fill( state, dst, expr, extent ) );
    }

    Expr reallocate( exec::State &state, const Expr &address, const Expr &extent )
    {
        return value( MemoryAccess::reallocate( state, address, extent ) );
    }

    void symbolize( exec::State &state, const Expr &address, const Expr &extent )
    {
        value( MemoryAccess::symbolize( state, address, extent ) );
    }

    Expr load( exec::State &state, const Expr &address, u64 bytes )
    {
        return value( MemoryAccess::load( state, address, bytes ) );
    }

    void store( exec::State &state, const Expr &address, u64 bytes, const Expr &expr )
    {
        value( MemoryAccess::store( state, address, bytes, expr ) );
    }
};

} // namespace sala::sym::test
