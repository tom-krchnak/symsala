#pragma once

#include "exec/fixture/query_failure.hpp"
#include "exec/branch/transitions.hpp"
#include "exec/mem/transition.hpp"


namespace sala::sym::test
{

struct PathFeasibilityFixture : QueryFailureFixture
{
    bool may( const Expr &condition, const exec::PathCond &path )
    {
        const auto result = queries.may_be_true_on_path( condition, path );
        SYMSALA_CHECK( result.has_value() );
        return result.value();
    }

    bool feasible( const exec::PathCond &path )
    {
        return may( ctx.TRUE, path );
    }

    exec::MemoryOutcomes< Unit > memory( exec::State &state )
    {
        auto step = mem::Memory::Step< Unit >::success( ctx.TRUE, mem::State{}, Unit{} );
        exec::MemoryTransitions transitions( states, queries );
        return transitions.apply( state, std::move( step ) );
    }

    exec::MemoryOutcomes< Unit > guarded_memory( const Expr &guard )
    {
        auto step = mem::Memory::Step< Unit >::success( guard, mem::State{}, Unit{} );
        step.add_success( !guard, mem::State{}, Unit{} );
        exec::MemoryTransitions transitions( states, queries );
        return transitions.apply( state, std::move( step ) );
    }

    exec::BranchOutcomes branch( const Expr &condition )
    {
        exec::BranchTransitions transitions( states, queries );
        return transitions.apply( state, exec::eval::Branch{ condition, 1, 2 } );
    }

    void check_queries( u32 expected )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = faults.checks,
            .expected = expected,
        } );
    }

    exec::StateManager states{ _stats.exec };
    exec::State &state = states.create( mem::State{} );
    exec::PathCond path;
};

} // namespace sala::sym::test
