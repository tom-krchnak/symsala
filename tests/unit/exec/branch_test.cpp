#include "framework.hpp"
#include "fixture/branch.hpp"
#include "exec/exec.hpp"
#include "search/dfs.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( symbolic_branches )
{
    subtest( "evaluator_branch_forks_both_feasible_arms", []
    {
        BranchFixture f;
        f.set_local( 0, f.ctx.make( Expr::Op::Ite, f.condition,
            f.value( 1, 8 ), f.value( 0, 8 ) ) );
        f.add( Opcode::BRANCH, { { 0, Descriptor::LOCAL } } );
        f.successors( 0, { f.false_block, f.true_block } );
        const auto result = f.evaluator->step( *f.state );
        const auto &branch = result_as< exec::eval::Branch >( result );
        exec::BranchTransitions transitions( f.states, f.queries );
        const auto arms = transitions.apply( *f.state, branch );

        SYMSALA_CHECK_EQUAL( arms.size(), 2u );
        SYMSALA_CHECK_EQUAL( f.states.states().size(), 2u );
        SYMSALA_CHECK_EQUAL( arms[ 0 ].block, f.false_block );
        SYMSALA_CHECK_EQUAL( arms[ 1 ].block, f.true_block );
        SYMSALA_CHECK( arms[ 0 ].state == f.state );
        SYMSALA_CHECK( arms[ 0 ].state != arms[ 1 ].state );
        SYMSALA_CHECK( !arms[ 0 ].failure && !arms[ 1 ].failure );
        SYMSALA_CHECK_EXPR( f.solvers, arms[ 0 ].guard,
            f.ctx.make( Expr::Op::Not, f.condition ) );
        SYMSALA_CHECK_EXPR( f.solvers, arms[ 1 ].guard, f.condition );
        SYMSALA_CHECK( f.feasible( *arms[ 0 ].state ) );
        SYMSALA_CHECK( f.feasible( *arms[ 1 ].state ) );
        SYMSALA_CHECK( f.proves( *arms[ 0 ].state, arms[ 0 ].guard ) );
        SYMSALA_CHECK( f.proves( *arms[ 1 ].state, arms[ 1 ].guard ) );
        SYMSALA_CHECK_EQUAL( arms[ 0 ].state->frame().loc.instr, 0u );
        SYMSALA_CHECK_EQUAL( arms[ 1 ].state->frame().loc.instr, 0u );
    } );

    subtest( "forks_keep_memory_frames_and_scope_counters_independent", []
    {
        BranchFixture f;
        f.set_local( 1, 17 );
        const auto address = f.local( 1 );
        const auto arms = f.fork( f.condition );
        auto &left = *arms[ 0 ].state;
        auto &right = *arms[ 1 ].state;
        f.memory->store( left, address, 4, f.value( 41, 32 ) );
        left.frame().loc = { .func = 5, .block = 6, .instr = 7 };

        SYMSALA_CHECK_EQUAL( f.memory->load( right, address, 4 ).numeral_u64(), 17u );
        SYMSALA_CHECK_EQUAL( right.frame().loc.func, 0u );
        SYMSALA_CHECK_EQUAL( right.frame().loc.block, 0u );
        SYMSALA_CHECK_EQUAL( right.frame().loc.instr, 0u );
        SYMSALA_CHECK_EQUAL( left.new_scope(), right.new_scope() );
        SYMSALA_CHECK( left.id != right.id );
    } );

    subtest( "repeated_and_complementary_conditions_prune_contradictions", []
    {
        BranchFixture f;
        const auto arms = f.fork( f.condition );
        exec::BranchTransitions transitions( f.states, f.queries );
        for ( const auto &arm : arms )
        {
            const auto repeated = transitions.apply( *arm.state,
                exec::eval::Branch{ f.condition, f.false_block, f.true_block } );
            SYMSALA_CHECK_EQUAL( repeated.size(), 1u );
            SYMSALA_CHECK( repeated[ 0 ].state == arm.state );
            SYMSALA_CHECK_EQUAL( repeated[ 0 ].block, arm.block );
            const auto complement = transitions.apply( *arm.state,
                exec::eval::Branch{ f.ctx.make( Expr::Op::Not, f.condition ),
                    f.false_block, f.true_block } );
            SYMSALA_CHECK_EQUAL( complement.size(), 1u );
            SYMSALA_CHECK( complement[ 0 ].block != arm.block );
        }
        SYMSALA_CHECK_EQUAL( f.states.states().size(), 2u );
    } );

    subtest( "parent_constraints_are_inherited_before_sibling_guards", []
    {
        BranchFixture f;
        const auto prefix = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
        f.state->path_cond.add( prefix );
        const auto arms = f.fork( f.condition );

        for ( const auto &arm : arms )
        {
            SYMSALA_CHECK_EQUAL( arm.state->path_cond.constraints().size(), 2u );
            SYMSALA_CHECK( f.feasible( *arm.state ) );
            SYMSALA_CHECK( f.proves( *arm.state, prefix ) );
            SYMSALA_CHECK( f.proves( *arm.state, arm.guard ) );
            SYMSALA_CHECK_EQUAL( arm.state->status, exec::State::Status::Running );
        }
    } );

    subtest( "nested_conditions_keep_all_four_correlated_paths_feasible", []
    {
        BranchFixture f;
        const auto second = f.ctx.fresh( "second", f.ctx.bool_sort() );
        const auto first = f.fork( f.condition );
        exec::BranchTransitions transitions( f.states, f.queries );
        for ( const auto &parent : first )
        {
            const auto branch = exec::eval::Branch{ second, f.false_block, f.true_block };
            const auto children = transitions.apply( *parent.state, branch );

            SYMSALA_CHECK_EQUAL( children.size(), 2u );

            for ( const auto &child : children )
            {
                SYMSALA_CHECK( f.feasible( *child.state ) );
                SYMSALA_CHECK( f.proves( *child.state, parent.guard ) );
                SYMSALA_CHECK( f.proves( *child.state, child.guard ) );
            }
        }

        SYMSALA_CHECK_EQUAL( f.states.states().size(), 4u );
    } );

    subtest( "equal_targets_do_not_discard_either_guard", []
    {
        BranchFixture f;

        const auto branch = exec::eval::Branch{ f.condition, f.true_block, f.true_block };
        exec::BranchTransitions transitions( f.states, f.queries );
        const auto arms = transitions.apply( *f.state, branch );

        SYMSALA_CHECK_EQUAL( arms.size(), 2u );

        for ( const auto &arm : arms )
        {
            SYMSALA_CHECK_EQUAL( arm.block, f.true_block );
            SYMSALA_CHECK( f.feasible( *arm.state ) );
            SYMSALA_CHECK( f.proves( *arm.state, arm.guard ) );
        }
    } );

    subtest( "an_inconsistent_path_has_no_successor", []
    {
        BranchFixture f;
        f.state->path_cond.add( f.condition );
        f.state->path_cond.add( f.ctx.make( Expr::Op::Not, f.condition ) );
        const auto arms = f.fork( f.condition );

        SYMSALA_CHECK( arms.empty() );
        SYMSALA_CHECK_EQUAL( f.state->status, exec::State::Status::Infeasible );
        SYMSALA_CHECK( !f.state->terminal );
        SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
        SYMSALA_CHECK_EQUAL( exec::result( f.states ), exec::RunResult::Exhausted );
    } );

    subtest( "ordered_successors_keep_false_first_DFS_order", []
    {
        BranchFixture f;
        const auto arms = f.fork( f.condition );
        exec::State *successors[] = { arms[ 0 ].state, arms[ 1 ].state };
        search::DFS search;
        search.update( *f.state, successors );

        SYMSALA_CHECK( &search.take() == arms[ 0 ].state );
        SYMSALA_CHECK( &search.take() == arms[ 1 ].state );
        SYMSALA_CHECK( search.empty() );
    } );

    subtest( "literal_and_simplified_conditions_do_not_query_the_solver", []
    {
        for ( const auto value : { false, true } )
        {
            FaultBranchFixture f;
            const auto condition = f.ctx.bool_val( value );
            const auto arms = f.fork( condition );

            SYMSALA_CHECK_EQUAL( arms.size(), 1u );
            SYMSALA_CHECK( arms[ 0 ].state == f.state );
            SYMSALA_CHECK_EQUAL( arms[ 0 ].block, value ? 2u : 1u );
            SYMSALA_CHECK_EQUAL( f.faults.checks, 0u );
            SYMSALA_CHECK( f.state->path_cond.constraints().empty() );

            const auto predicate = f.ctx.fresh( "predicate", f.ctx.bool_sort() );
            const auto simplified = f.fork( f.ctx.make( Expr::Op::Eq, predicate, predicate ) );

            SYMSALA_CHECK_EQUAL( simplified[ 0 ].block, 2u );
            SYMSALA_CHECK_EQUAL( f.faults.checks, 0u );
        }
    } );

    subtest( "invalid_conditions_leave_the_state_unchanged", []
    {
        BranchFixture f;
        smt::Context other( smt::ProviderKind::Z3 );

        const std::array conditions =
        {
            Expr{}, f.value( 1, 1 ), other.terms().bool_val( false )
        };

        for ( const auto &condition : conditions )
            SYMSALA_CHECK_THROWS_AS( f.fork( condition ), exc::Error );

        SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
        SYMSALA_CHECK( f.state->path_cond.constraints().empty() );
        SYMSALA_CHECK_EQUAL( f.state->status, exec::State::Status::Running );
    } );

    subtest( "terminal_states_cannot_branch_even_on_a_literal", []
    {
        BranchFixture f;
        f.state->status = exec::State::Status::Completed;

        SYMSALA_CHECK_THROWS_AS( f.fork( f.ctx.bool_val( true ) ), exc::Error );
    } );

    for ( const auto unknown_at : { 1u, 2u } )
    {
        subtest( "one_unknown_arm_" + std::to_string( unknown_at ), [ = ]
        {
            FaultBranchFixture f;
            const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
            f.faults.unknown_at = unknown_at;
            f.faults.reason = "timeout";
            const auto arms = f.fork( condition );

            SYMSALA_CHECK_EQUAL( arms.size(), 2u );
            SYMSALA_CHECK_EQUAL( f.faults.checks, 2u );

            const auto &failed = arms[ unknown_at - 1 ];
            const auto &feasible = arms[ 2 - unknown_at ];

            SYMSALA_CHECK( failed.failure.has_value() );
            SYMSALA_CHECK_EQUAL( failed.failure->kind, mem::IncompleteKind::SolverTimeout );
            SYMSALA_CHECK_EQUAL( failed.failure->reason, "timeout" );
            SYMSALA_CHECK( !feasible.failure );
            SYMSALA_CHECK( feasible.state == f.state );
            SYMSALA_CHECK( failed.state != f.state );
            SYMSALA_CHECK( failed.state->path_cond.constraints().empty() );
            SYMSALA_CHECK_EQUAL( feasible.state->path_cond.constraints().size(), 1u );
            SYMSALA_CHECK_EQUAL( failed.state->frame().loc.instr, 0u );
        } );
    }

    for ( const auto value : { false, true } )
    {
        subtest( "unknown_with_unsat_sibling_" + std::to_string( value ), [ = ]
        {
            FaultBranchFixture f;
            const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
            f.state->path_cond.add( value ? condition : f.ctx.make( Expr::Op::Not, condition ) );
            f.faults.unknown_at = value ? 2 : 1;
            const auto arms = f.fork( condition );

            SYMSALA_CHECK_EQUAL( arms.size(), 1u );
            SYMSALA_CHECK( arms[ 0 ].state == f.state );
            SYMSALA_CHECK_EQUAL( arms[ 0 ].block, value ? 2u : 1u );
            SYMSALA_CHECK( arms[ 0 ].failure.has_value() );
            SYMSALA_CHECK_EQUAL( arms[ 0 ].failure->kind, mem::IncompleteKind::SolverUnknown );
            SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
        } );
    }

    subtest( "both_unknown_arms_are_retained_without_a_success", []
    {
        FaultBranchFixture f;
        const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
        f.faults.unknown = true;
        const auto arms = f.fork( condition );

        SYMSALA_CHECK_EQUAL( arms.size(), 2u );
        SYMSALA_CHECK_EQUAL( f.states.states().size(), 2u );

        for ( const auto &arm : arms )
        {
            SYMSALA_CHECK( arm.failure.has_value() );
            SYMSALA_CHECK_EQUAL( arm.failure->kind, mem::IncompleteKind::SolverUnknown );
            SYMSALA_CHECK( arm.state->path_cond.constraints().empty() );
        }
    } );

    for ( const auto kind : { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure } )
    {
        for ( const auto skip : { 0u, 1u } )
        {
            const auto prefix = kind == exec::QueryFailureKind::Unsupported
                ? std::string( "unsupported_arm_" ) : std::string( "failed_arm_" );

            subtest( prefix + std::to_string( skip ), [ = ]
            {
                FaultBranchFixture f;
                const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
                f.faults.stage = QueryStage::Check;
                f.faults.kind = kind;
                f.faults.skip = skip;
                const auto arms = f.fork( condition );

                SYMSALA_CHECK_EQUAL( arms.size(), 2u );

                const auto &failed = arms[ skip ];
                const auto &feasible = arms[ 1 - skip ];

                SYMSALA_CHECK( failed.failure.has_value() );

                const auto expected = kind == exec::QueryFailureKind::Unsupported
                    ? mem::IncompleteKind::Unsupported : mem::IncompleteKind::SolverFailure;

                SYMSALA_CHECK_EQUAL( failed.failure->kind, expected );
                SYMSALA_CHECK( failed.failure->reason.find( f.faults.reason )
                    != std::string::npos );
                SYMSALA_CHECK( !feasible.failure );
                SYMSALA_CHECK( feasible.state == f.state );
                SYMSALA_CHECK( failed.state->path_cond.constraints().empty() );
            } );
        }
    }
}

} // namespace sala::sym::test
