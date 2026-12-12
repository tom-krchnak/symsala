#pragma once

#include "exec/fixture/memory_outcomes.hpp"
#include "exec/mem/memory.hpp"

namespace sala::sym::test
{

struct MemoryDriver : exec::MemoryAccess
{
    using MemoryAccess::MemoryAccess;
    using MemoryAccess::load;
    using MemoryAccess::store;

    Expr allocate( exec::State &state, const mem::AllocRequest &request )
    {
        return memory_value( MemoryAccess::allocate( state, request ) ).base;
    }

    void deallocate( exec::State &state, const Expr &address )
    {
        memory_value( MemoryAccess::deallocate( state, address ) );
    }

    void copy( exec::State &state, const Expr &dst, const Expr &src,
        const Expr &extent, mem::OverlapPolicy overlap )
    {
        memory_value( MemoryAccess::copy( state, dst, src, extent, overlap ) );
    }

    void fill( exec::State &state, const Expr &dst, const Expr &expr, const Expr &extent )
    {
        memory_value( MemoryAccess::fill( state, dst, expr, extent ) );
    }

    Expr reallocate( exec::State &state, const Expr &address, const Expr &extent )
    {
        return memory_value( MemoryAccess::reallocate( state, address, extent ) );
    }

    void symbolize( exec::State &state, const Expr &address, const Expr &extent )
    {
        memory_value( MemoryAccess::symbolize( state, address, extent ) );
    }

    Expr load( exec::State &state, const Expr &address, u64 bytes )
    {
        return memory_value( MemoryAccess::load( state, address, bytes ) );
    }

    void store( exec::State &state, const Expr &address, u64 bytes, const Expr &expr )
    {
        memory_value( MemoryAccess::store( state, address, bytes, expr ) );
    }
};

} // namespace sala::sym::test
