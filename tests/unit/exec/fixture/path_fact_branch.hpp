#pragma once

#include "exec/fixture/branch.hpp"


namespace sala::sym::test
{

struct PathFactBranchFixture : FaultBranchFixture
{
    PathFactBranchFixture()
    {
        faults.assumptions = true;
        auto solver = owner.solvers().create();
        SYMSALA_CHECK( solver.supports_assumptions() );
    }

    exec::BranchOutcomes branch( exec::State &input, const Expr &condition )
    {
        exec::BranchTransitions transitions( states, queries, true );
        return transitions.apply( input, exec::eval::Branch{ condition, 1, 2 } );
    }

    void certify( exec::PathCond &path )
    {
        const auto result = queries.may_be_true_on_path( ctx.TRUE, path );
        SYMSALA_CHECK( result.has_value() && result.value() );
        SYMSALA_CHECK( path.known_feasible() );
    }

    void check_single( const exec::BranchOutcomes &arms, exec::State &input,
        u32 block )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state,
            .expected = &input,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].block,
            .expected = block,
        } );
        SYMSALA_CHECK( !arms[ 0 ].failure );
        SYMSALA_CHECK( input.path_cond.known_feasible() );
    }

    void check_delta( u32 before )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = faults.checks - before,
            .expected = 0u,
        } );
    }
};

} // namespace sala::sym::test
