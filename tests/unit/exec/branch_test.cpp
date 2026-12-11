#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/branch.hpp"
#include "exec/exec.hpp"
#include "search/dfs.hpp"
#include "utils/string.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( both_feasible_arms )
{
    BranchFixture f;

    f.set_local( 0, ite( f.condition, f.value( 1, 8 ), f.value( 0, 8 ) ) );
    f.add( Opcode::BRANCH, { { 0, Descriptor::LOCAL } } );
    f.successors( 0, { f.false_block, f.true_block } );
    const auto result = f.evaluator->step( *f.state );
    const auto &branch = result_as< exec::eval::Branch >( result );
    exec::BranchTransitions transitions( f.states, f.queries );
    const auto arms = transitions.apply( *f.state, branch );

    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 0 ].block,
        .expected = f.false_block,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 1 ].block,
        .expected = f.true_block,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 0 ].state,
        .expected = f.state,
    } );
    SYMSALA_CHECK( arms[ 0 ].state != arms[ 1 ].state );
    SYMSALA_CHECK( !arms[ 0 ].failure && !arms[ 1 ].failure );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = arms[ 0 ].guard,
        .expected = !f.condition,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = arms[ 1 ].guard,
        .expected = f.condition,
    } );
    SYMSALA_CHECK( f.feasible( *arms[ 0 ].state ) );
    SYMSALA_CHECK( f.feasible( *arms[ 1 ].state ) );
    SYMSALA_CHECK( f.proves( *arms[ 0 ].state, arms[ 0 ].guard ) );
    SYMSALA_CHECK( f.proves( *arms[ 1 ].state, arms[ 1 ].guard ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 0 ].state->frame().loc.instr,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 1 ].state->frame().loc.instr,
        .expected = 0u,
    } );
}

SYMSALA_TEST( complementary_check_reuses_prefix )
{
    for ( const bool constrained : { false, true } )
    {
        BranchFixture f;
        if ( constrained )
        {
            f.state->path_cond.add( f.condition );
            const auto sat = f.queries.may_be_true_on_path( f.ctx.TRUE, f.state->path_cond );
            SYMSALA_CHECK( sat.has_value() && sat.value() );
        }

        exec::BranchTransitions transitions( f.states, f.queries );
        const auto arms = transitions.apply( *f.state,
            exec::eval::Branch{ f.condition, f.false_block, f.true_block } );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = constrained ? 1u : 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.back().block,
            .expected = f.true_block
        } );
        for ( const auto &arm : arms )
            SYMSALA_CHECK( !arm.failure && f.proves( *arm.state, arm.guard ) );
    }
}

SYMSALA_TEST( complementary_inference_requires_a_feasible_certificate )
{
    const std::array certificates = { false, true };
    for_subtests( combinations( certificates ), [ & ]( const bool certified )
    {
        FaultBranchFixture f;
        const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
        const auto related = f.ctx.fresh( "related", f.ctx.bool_sort() );
        f.state->path_cond.add( condition == related );
        f.state->path_cond.add( related );
        if ( certified )
        {
            const auto sat = f.queries.may_be_true_on_path( f.ctx.TRUE, f.state->path_cond );
            SYMSALA_CHECK( sat.has_value() && sat.value() );
        }
        SYMSALA_CHECK( !f.state->path_cond.known_truth( !condition ).has_value() );
        const auto before = f.faults.checks;
        const auto arms = f.fork( condition );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.checks - before,
            .expected = certified ? 1u : 2u,
        } );
        SYMSALA_CHECK_EQUAL( { .actual = arms.size(), .expected = 1u } );
        SYMSALA_CHECK_EQUAL( { .actual = arms[ 0 ].block, .expected = 2u } );
        SYMSALA_CHECK( !arms[ 0 ].failure );
        SYMSALA_CHECK( arms[ 0 ].state->path_cond.known_feasible() );
        SYMSALA_CHECK_EXPR( f.owner.solvers(), {
            .actual = arms[ 0 ].guard,
            .expected = condition,
        } );
    } );
}

SYMSALA_TEST( complementary_arms_reuse_only_the_current_branch_prefix )
{
    FaultBranchFixture f;
    f.faults.assumptions = true;
    auto solver = f.owner.solvers().create();
    SYMSALA_CHECK( solver.supports_assumptions() );
    const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
    const auto prefix = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
    f.state->path_cond.add( prefix );
    u32 resets = 0;
    u32 additions = 0;
    f.faults.before_stage = [ & ]( QueryStage stage )
    {
        resets += stage == QueryStage::Reset;
        additions += stage == QueryStage::Add;
    };
    const auto arms = f.fork( condition );
    SYMSALA_CHECK_EQUAL( { .actual = arms.size(), .expected = 2u } );
    SYMSALA_CHECK_EQUAL( { .actual = f.faults.checks, .expected = 2u } );
    SYMSALA_CHECK_EQUAL( { .actual = resets, .expected = 1u } );
    SYMSALA_CHECK_EQUAL( { .actual = additions, .expected = 1u } );
    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK( !arm.failure );
        const auto proof = f.queries.must_be_true( prefix, arm.state->path_cond.constraints() );
        SYMSALA_CHECK( proof.has_value() && proof.value() );
    }
}

SYMSALA_TEST( independent_forks )
{
    BranchFixture f;

    f.set_local( 1, 17 );
    const auto address = f.local( 1 );
    const auto arms = f.fork( f.condition );
    auto &left = *arms[ 0 ].state;
    auto &right = *arms[ 1 ].state;
    f.memory->store( left, address, 4, f.value( 41, 32 ) );
    left.frame().loc = { .func = 5, .block = 6, .instr = 7 };

    SYMSALA_CHECK_EQUAL( {
        .actual = f.memory->load( right, address, 4 ).numeral_u64(),
        .expected = 17u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = right.frame().loc.func,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = right.frame().loc.block,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = right.frame().loc.instr,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = left.new_scope(),
        .expected = right.new_scope(),
    } );
    SYMSALA_CHECK( left.id != right.id );
}

SYMSALA_TEST( contradiction_pruning )
{
    BranchFixture f;

    const auto arms = f.fork( f.condition );
    exec::BranchTransitions transitions( f.states, f.queries );

    for ( const auto &arm : arms )
    {
        const auto repeated = transitions.apply( *arm.state,
            exec::eval::Branch{ f.condition, f.false_block, f.true_block } );

        SYMSALA_CHECK_EQUAL( {
            .actual = repeated.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = repeated[ 0 ].state,
            .expected = arm.state,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = repeated[ 0 ].block,
            .expected = arm.block,
        } );

        const auto complement = transitions.apply( *arm.state,
            exec::eval::Branch{ !f.condition, f.false_block, f.true_block } );

        SYMSALA_CHECK_EQUAL( {
            .actual = complement.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( complement[ 0 ].block != arm.block );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 2u,
    } );
}

SYMSALA_TEST( inherited_constraints )
{
    BranchFixture f;

    const auto prefix = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
    f.state->path_cond.add( prefix );
    const auto arms = f.fork( f.condition );

    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = arm.state->path_cond.constraints().size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( f.feasible( *arm.state ) );
        SYMSALA_CHECK( f.proves( *arm.state, prefix ) );
        SYMSALA_CHECK( f.proves( *arm.state, arm.guard ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = arm.state->status(),
            .expected = exec::State::Status::Running,
        } );
    }
}

SYMSALA_TEST( nested_paths )
{
    BranchFixture f;

    const auto second = f.ctx.fresh( "second", f.ctx.bool_sort() );
    const auto first = f.fork( f.condition );
    exec::BranchTransitions transitions( f.states, f.queries );

    for ( const auto &parent : first )
    {
        const auto branch = exec::eval::Branch{ second, f.false_block, f.true_block };
        const auto children = transitions.apply( *parent.state, branch );

        SYMSALA_CHECK_EQUAL( {
            .actual = children.size(),
            .expected = 2u,
        } );

        for ( const auto &child : children )
        {
            SYMSALA_CHECK( f.feasible( *child.state ) );
            SYMSALA_CHECK( f.proves( *child.state, parent.guard ) );
            SYMSALA_CHECK( f.proves( *child.state, child.guard ) );
        }
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 4u,
    } );
}

SYMSALA_TEST( equal_targets )
{
    BranchFixture f;

    const auto branch = exec::eval::Branch{ f.condition, f.true_block, f.true_block };
    exec::BranchTransitions transitions( f.states, f.queries );
    const auto arms = transitions.apply( *f.state, branch );

    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );

    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = arm.block,
            .expected = f.true_block,
        } );
        SYMSALA_CHECK( f.feasible( *arm.state ) );
        SYMSALA_CHECK( f.proves( *arm.state, arm.guard ) );
    }
}

SYMSALA_TEST( inconsistent_path )
{
    BranchFixture f;

    f.state->path_cond.add( f.condition );
    f.state->path_cond.add( !f.condition );

    const auto arms = f.fork( f.condition );

    SYMSALA_CHECK( arms.empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.state->status(),
        .expected = exec::State::Status::Infeasible,
    } );
    SYMSALA_CHECK( !f.state->terminal );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( f.states ),
        .expected = exec::RunResult::Exhausted,
    } );
}

SYMSALA_TEST( false_first_order )
{
    BranchFixture f;

    const auto arms = f.fork( f.condition );
    exec::State *successors[] = { arms[ 0 ].state, arms[ 1 ].state };
    search::DFS search;
    search.update( *f.state, successors );

    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = arms[ 0 ].state->id,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = arms[ 1 ].state->id,
    } );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( constant_conditions )
{
    for ( const auto value : { false, true } )
    {
        FaultBranchFixture f;

        const auto condition = f.ctx.bool_val( value );
        const auto arms = f.fork( condition );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state,
            .expected = f.state,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].block,
            .expected = value ? 2u : 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.checks,
            .expected = 0u,
        } );
        SYMSALA_CHECK( f.state->path_cond.constraints().empty() );

        const auto predicate = f.ctx.fresh( "predicate", f.ctx.bool_sort() );
        const auto simplified = f.fork( ( predicate == predicate ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = simplified[ 0 ].block,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.checks,
            .expected = 0u,
        } );
    }
}

SYMSALA_TEST( invalid_conditions )
{
    BranchFixture f;
    smt::Context other( smt::ProviderKind::Z3 );

    const std::array conditions =
    {
        Expr{}, f.value( 1, 1 ), other.terms().bool_val( false )
    };

    for ( const auto &condition : conditions )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.fork( condition ) );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK( f.state->path_cond.constraints().empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.state->status(),
        .expected = exec::State::Status::Running,
    } );
}

SYMSALA_TEST( terminal_states )
{
    BranchFixture f;

    f.states.set_status( *f.state, exec::State::Status::Completed );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.fork( f.ctx.bool_val( true ) ) );
}

SYMSALA_TEST( one_unknown_arm )
{
    for ( const auto unknown_at : { 1u, 2u } )
    {
        subtest( "one_unknown_arm_" + std::to_string( unknown_at ), [ = ]
        {
            FaultBranchFixture f;

            const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
            f.faults.unknown_at = unknown_at;
            f.faults.reason = "timeout";

            const auto arms = f.fork( condition );

            SYMSALA_CHECK_EQUAL( {
                .actual = arms.size(),
                .expected = 2u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.faults.checks,
                .expected = 2u,
            } );

            const auto &failed = arms[ unknown_at - 1 ];
            const auto &feasible = arms[ 2 - unknown_at ];

            SYMSALA_CHECK( failed.failure.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = failed.failure->kind,
                .expected = mem::IncompleteKind::SolverTimeout,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = failed.failure->reason,
                .expected = "timeout",
            } );
            SYMSALA_CHECK( !feasible.failure );
            SYMSALA_CHECK_EQUAL( {
                .actual = feasible.state,
                .expected = f.state,
            } );
            SYMSALA_CHECK( failed.state != f.state );
            SYMSALA_CHECK( failed.state->path_cond.constraints().empty() );
            SYMSALA_CHECK_EQUAL( {
                .actual = feasible.state->path_cond.constraints().size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = failed.state->frame().loc.instr,
                .expected = 0u,
            } );
        } );
    }
}

SYMSALA_TEST( unknown_and_unsat )
{
    for ( const auto value : { false, true } )
    {
        subtest( "unknown_with_unsat_sibling_" + std::to_string( value ), [ = ]
        {
            FaultBranchFixture f;

            const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
            f.state->path_cond.add( value
                ? condition
                : !condition );
            f.faults.unknown_at = value
                ? 2
                : 1;

            const auto arms = f.fork( condition );

            SYMSALA_CHECK_EQUAL( {
                .actual = arms.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = arms[ 0 ].state,
                .expected = f.state,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = arms[ 0 ].block,
                .expected = value
                    ? 2u
                    : 1u,
            } );
            SYMSALA_CHECK( arms[ 0 ].failure.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = arms[ 0 ].failure->kind,
                .expected = mem::IncompleteKind::SolverUnknown,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.states().size(),
                .expected = 1u,
            } );
        } );
    }
}

SYMSALA_TEST( both_unknown_arms )
{
    FaultBranchFixture f;

    const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
    f.faults.unknown = true;

    const auto arms = f.fork( condition );

    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 2u,
    } );

    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK( arm.failure.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = arm.failure->kind,
            .expected = mem::IncompleteKind::SolverUnknown,
        } );
        SYMSALA_CHECK( arm.state->path_cond.constraints().empty() );
    }
}

SYMSALA_TEST( query_failure_isolation )
{
    const std::array kind_cases =
        {
            exec::QueryFailureKind::Unsupported,
            exec::QueryFailureKind::Failure,
        };
    const std::array skip_cases = { 0u, 1u };

    for_subtests( combinations( kind_cases, skip_cases ),
        [ & ]( const auto kind, const auto skip )
    {
        FaultBranchFixture f;

        const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
        f.faults.stage = QueryStage::Check;
        f.faults.kind = kind;
        f.faults.skip = skip;

        const auto arms = f.fork( condition );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );

        const auto &failed = arms[ skip ];
        const auto &feasible = arms[ 1 - skip ];

        SYMSALA_CHECK( failed.failure.has_value() );

        const auto expected = kind == exec::QueryFailureKind::Unsupported
            ? mem::IncompleteKind::Unsupported
            : mem::IncompleteKind::SolverFailure;

        SYMSALA_CHECK_EQUAL( {
            .actual = failed.failure->kind,
            .expected = expected,
        } );
        SYMSALA_CHECK( util::contains( failed.failure->reason, f.faults.reason ) );
        SYMSALA_CHECK( !feasible.failure );
        SYMSALA_CHECK_EQUAL( {
            .actual = feasible.state,
            .expected = f.state,
        } );
        SYMSALA_CHECK( failed.state->path_cond.constraints().empty() );
    } );
}

} // namespace sala::sym::test
