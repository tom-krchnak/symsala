#pragma once

#include "mem/fixture/symbolic_bulk.hpp"


namespace sala::sym::test
{

struct SymbolicReallocateFixture : SymbolicBulkFixture
{
    using SymbolicBulkFixture::SymbolicBulkFixture;

    Expr incomplete_guard( const mem::Memory::Step< Expr > &step,
        mem::IncompleteKind kind )
    {
        auto guard = ctx.FALSE;
        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( step[ i ].is_incomplete() && step[ i ].incomplete().kind == kind )
                guard = guard || step[ i ].guard;
        }

        return guard.simplify();
    }

    Expr live_base( const mem::State &state, const Expr &base )
    {
        return MemoryInspection::live_base( state, memory.layout(), base );
    }

    template< typename Check >
    void check_successes( const mem::Memory::Step< Expr > &step, Check check )
    {
        check_partition( step );
        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( !step[ i ].is_success() )
                continue;

            path.push_back( step[ i ].guard );
            check( step[ i ].state(), step[ i ].value() );
            path.pop_back();
        }
    }
};

} // namespace sala::sym::test
