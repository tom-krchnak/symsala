#pragma once

#include "mem/alloc/scope_index.hpp"
#include "mem/fixture/memory.hpp"

#include <map>
#include <vector>


namespace sala::sym::test
{

struct ScopeIndexFixture
{
    void append( opt< mem::ScopeId > scope, std::size_t record )
    {
        index.append( scope, record, [ & ] { records.push_back( record ); } );
    }

    std::vector< std::size_t > retire( mem::ScopeId scope )
    {
        std::vector< std::size_t > retired;
        index.retire( scope, [ & ]( const std::size_t record )
        {
            retired.push_back( record );
        } );
        return retired;
    }

    mem::ScopeIndex index;
    std::vector< std::size_t > records;
};

struct ScopeIndexOracle
{
    ScopeIndexFixture actual;
    std::map< mem::ScopeId, std::vector< std::size_t > > expected;
};

struct IndexedRetireFixture : MemoryFixture
{
    using MemoryFixture::MemoryFixture;

    enum class Promotion
    {
        Never,
        BeforeRetirement,
        AfterRetirement,
    };

    void promote()
    {
        allocator().promote( ctx, memory.layout() );
    }

    void check_live( const mem::State &source, const Expr &address, bool alive )
    {
        SYMSALA_CHECK_EXPR( solvers, {
            .actual = live_base( source, memory.layout(), address ),
            .expected = ctx.bool_val( alive )
        } );
    }

    Expr uninitialized_stack( u64 bytes, mem::ScopeId scope )
    {
        return allocate_stack( bytes, scope, mem::InitialContents::Uninitialized );
    }
};

} // namespace sala::sym::test
