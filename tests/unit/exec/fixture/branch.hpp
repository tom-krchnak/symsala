#pragma once

#include "exec/branch.hpp"
#include "eval/fixture/evaluator.hpp"
#include "exec/fixture/query_failure.hpp"


namespace sala::sym::test
{

struct BranchFixture : EvaluatorFixture
{
    BranchFixture() : EvaluatorFixture( { 1, 4 } ) {}

    exec::BranchOutcomes fork( const Expr &predicate )
    {
        const auto branch = exec::eval::Branch{ predicate, false_block, true_block };
        exec::BranchTransitions transitions( states, queries );
        return transitions.apply( *state, branch );
    }

    bool feasible( const exec::State &state )
    {
        const auto result = queries.may_be_true( ctx.bool_val( true ),
            state.path_cond.constraints() );
        const auto *answer = std::get_if< bool >( &result );

        SYMSALA_CHECK( answer );
        return *answer;
    }

    bool proves( const exec::State &state, const Expr &predicate )
    {
        const auto &constraints = state.path_cond.constraints();
        const auto result = queries.must_be_true( predicate, constraints );
        const auto *answer = std::get_if< bool >( &result );

        SYMSALA_CHECK( answer );
        return *answer;
    }

    exec::Queries queries{ solvers };
    Expr condition = ctx.fresh( "condition", ctx.bool_sort() );
    u32 false_block = add_block();
    u32 true_block = add_block();
};

struct FaultBranchFixture : QueryFailureFixture
{
    FaultBranchFixture()
    {
        state->frames.push_back( exec::Frame{ .scope = state->new_scope() } );
    }

    exec::BranchOutcomes fork( const Expr &predicate )
    {
        exec::BranchTransitions transitions( states, queries );
        return transitions.apply( *state, exec::eval::Branch{ predicate, 1, 2 } );
    }

    exec::StateManager states;
    exec::State *state = &states.create( mem::State{} );
};

} // namespace sala::sym::test
