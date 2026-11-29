#include "fixture/path_feasibility.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( empty_path_needs_no_solver )
{
    PathFeasibilityFixture f;

    f.faults.stage = QueryStage::Check;
    SYMSALA_CHECK( f.path.known_feasible() );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 0 );

    // The uncached API still performs an actual check, including at coverage hits.
    f.check_failure( f.queries.may_be_true( f.ctx.TRUE, f.path.constraints() ),
        exec::QueryFailureKind::Failure );
    SYMSALA_CHECK( f.path.known_feasible() );
}

SYMSALA_TEST( first_proof_is_reused )
{
    PathFeasibilityFixture f;

    f.path.add( f.ctx.fresh( "a", f.ctx.bool_sort() ) );
    SYMSALA_CHECK( !f.path.known_feasible() );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 1 );

    f.faults.stage = QueryStage::Reset;
    for ( u32 i = 0; i < 100; ++i )
        SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 1 );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.stage,
        .expected = QueryStage::Reset,
    } );
}

SYMSALA_TEST( sat_condition_certifies_only_its_assumptions )
{
    PathFeasibilityFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    f.path.add( a );
    SYMSALA_CHECK( f.may( b, f.path ) );
    SYMSALA_CHECK( f.path.known_feasible() );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 1 );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK( f.path.constraints()[ 0 ].identical( a ) );

    // A feasible path says nothing about a different, nonliteral condition.
    SYMSALA_CHECK( f.may( !b, f.path ) );
    SYMSALA_CHECK( !f.may( !a, f.path ) );
    f.check_queries( 3 );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 3 );
}

SYMSALA_TEST( unsat_condition_does_not_certify_its_assumptions )
{
    PathFeasibilityFixture f;

    f.path.add( f.ctx.fresh( "a", f.ctx.bool_sort() ) );
    SYMSALA_CHECK( !f.may( f.ctx.FALSE, f.path ) );
    SYMSALA_CHECK( !f.path.known_feasible() );
    f.check_queries( 1 );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 2 );
}

SYMSALA_TEST( false_and_duplicate_constraints )
{
    PathFeasibilityFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.path.add( a );
    f.path.add( f.ctx.TRUE );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 1 );

    f.path.add( f.ctx.FALSE );
    SYMSALA_CHECK( !f.path.known_feasible() );
    SYMSALA_CHECK( !f.feasible( f.path ) );
    SYMSALA_CHECK( !f.path.known_feasible() );
    f.check_queries( 2 );
}

SYMSALA_TEST( contradictory_extension_is_not_certified )
{
    PathFeasibilityFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.path.add( !a );
    SYMSALA_CHECK( !f.path.known_feasible() );
    SYMSALA_CHECK( !f.feasible( f.path ) );
    SYMSALA_CHECK( !f.feasible( f.path ) );
    f.check_queries( 3 );
}

SYMSALA_TEST( copied_and_assigned_proofs_are_isolated )
{
    PathFeasibilityFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );
    auto unproved = f.path;
    SYMSALA_CHECK( f.feasible( f.path ) );
    auto child = f.path;
    exec::PathCond assigned;
    assigned.add( f.ctx.FALSE );
    assigned = child;
    assigned = assigned;
    SYMSALA_CHECK( f.feasible( child ) );
    SYMSALA_CHECK( f.feasible( assigned ) );
    f.check_queries( 1 );
    SYMSALA_CHECK( !unproved.known_feasible() );

    child.add( !a );
    SYMSALA_CHECK( !f.feasible( child ) );
    SYMSALA_CHECK( f.feasible( assigned ) );
    SYMSALA_CHECK( f.feasible( f.path ) );
    f.check_queries( 2 );

    assigned = unproved;
    SYMSALA_CHECK( !assigned.known_feasible() );
    SYMSALA_CHECK( f.feasible( assigned ) );
    f.check_queries( 3 );
}

SYMSALA_TEST( move_and_reassignment_preserve_exact_proofs )
{
    PathFeasibilityFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );
    SYMSALA_CHECK( f.feasible( f.path ) );
    exec::PathCond moved( std::move( f.path ) );
    exec::PathCond assigned;
    assigned.add( f.ctx.FALSE );
    assigned = std::move( moved );
    SYMSALA_CHECK( f.feasible( assigned ) );
    f.check_queries( 1 );

    assigned.add( !a );
    SYMSALA_CHECK( !f.feasible( assigned ) );
    assigned = exec::PathCond{};
    SYMSALA_CHECK( f.feasible( assigned ) );
    f.check_queries( 2 );
}

SYMSALA_TEST( certificates_do_not_depend_on_solver_lifetime )
{
    for ( u32 i = 0; i < 4; ++i )
    {
        PathFeasibilityFixture f;

        f.path.add( f.ctx.fresh( "a", f.ctx.bool_sort() ) );
        SYMSALA_CHECK( !f.path.known_feasible() );
        {
            exec::Queries temporary( f.owner.solvers(), f._stats.solver );
            const auto result = temporary.may_be_true_on_path( f.ctx.TRUE, f.path );
            SYMSALA_CHECK( result.has_value() && result.value() );
        }
        SYMSALA_CHECK( f.feasible( f.path ) );
        f.check_queries( 1 );
    }
}

SYMSALA_TEST( validation_precedes_certificate_hits )
{
    PathFeasibilityFixture f;
    PathFeasibilityFixture other;

    f.path.add( f.ctx.TRUE ); // Empty, but bound to this expression context.
    for ( const auto &condition : { Expr{}, f.ctx.bv_val( 1, 1 ), other.ctx.TRUE } )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.may_be_true_on_path( condition, f.path ) );
    }
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        other.queries.may_be_true_on_path( other.ctx.TRUE, f.path ) );
    f.check_queries( 0 );
    other.check_queries( 0 );
}

SYMSALA_TEST( unknown_and_timeout_do_not_certify )
{
    for ( const auto &reason : { "incomplete", "timeout" } )
    {
        PathFeasibilityFixture f;

        f.path.add( f.ctx.fresh( "a", f.ctx.bool_sort() ) );
        f.faults.unknown = true;
        f.faults.reason = reason;
        const auto kind = std::string_view( reason ) == "timeout"
            ? exec::QueryFailureKind::Timeout : exec::QueryFailureKind::Unknown;
        for ( u32 i = 0; i < 2; ++i )
        {
            f.check_failure( f.queries.may_be_true_on_path( f.ctx.TRUE, f.path ), kind );
            SYMSALA_CHECK( !f.path.known_feasible() );
        }
        f.check_queries( 2 );
        f.faults.unknown = false;
        SYMSALA_CHECK( f.feasible( f.path ) );
        SYMSALA_CHECK( f.feasible( f.path ) );
        f.check_queries( 3 );
    }
}

SYMSALA_TEST( backend_failures_do_not_certify )
{
    for ( const auto stage : { QueryStage::Reset, QueryStage::Add,
            QueryStage::PrepareCheck, QueryStage::Check, QueryStage::FinishCheck,
            QueryStage::ReasonUnknown } )
    {
        for ( const auto kind : { exec::QueryFailureKind::Unsupported,
                exec::QueryFailureKind::Failure } )
        {
            PathFeasibilityFixture f;

            f.path.add( f.ctx.fresh( "a", f.ctx.bool_sort() ) );
            f.faults.stage = stage;
            f.faults.kind = kind;
            f.faults.unknown = stage == QueryStage::ReasonUnknown;
            f.check_failure( f.queries.may_be_true_on_path( f.ctx.TRUE, f.path ), kind );
            SYMSALA_CHECK( !f.path.known_feasible() );
            f.faults.unknown = false;
            SYMSALA_CHECK( f.feasible( f.path ) );
            const auto checks = f.faults.checks;
            SYMSALA_CHECK( f.feasible( f.path ) );
            f.check_queries( checks );
        }
    }
}

SYMSALA_TEST( branch_successors_inherit_sat_proofs )
{
    PathFeasibilityFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto arms = f.branch( a );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );
    f.check_queries( 2 );
    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK( !arm.failure );
        SYMSALA_CHECK( arm.state->path_cond.known_feasible() );
        const auto memory = f.memory( *arm.state );
        SYMSALA_CHECK( memory.size() == 1 && memory[ 0 ].result.has_value() );
    }
    f.check_queries( 2 );

    arms[ 0 ].state->path_cond.add( !arms[ 0 ].guard );
    SYMSALA_CHECK( f.memory( *arms[ 0 ].state ).empty() );
    SYMSALA_CHECK( arms[ 1 ].state->path_cond.known_feasible() );
    SYMSALA_CHECK( f.memory( *arms[ 1 ].state ).size() == 1 );
    f.check_queries( 3 );
}

SYMSALA_TEST( guarded_memory_successors_inherit_sat_proofs )
{
    PathFeasibilityFixture f;

    f.state.path_cond.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
    const auto arms = f.guarded_memory( f.ctx.fresh( "guard", f.ctx.bool_sort() ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );
    f.check_queries( 2 );
    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK( arm.result.has_value() );
        SYMSALA_CHECK( arm.state->path_cond.known_feasible() );
        SYMSALA_CHECK( arm.state->path_cond.constraints().size() == 2 );
        SYMSALA_CHECK( f.memory( *arm.state ).size() == 1 );
    }
    f.check_queries( 2 );
}

SYMSALA_TEST( incomplete_memory_outcome_is_not_certified )
{
    PathFeasibilityFixture f;

    f.state.path_cond.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
    f.faults.unknown = true;
    const auto arms = f.memory( f.state );
    SYMSALA_CHECK( arms.size() == 1 && !arms[ 0 ].result.has_value() );
    SYMSALA_CHECK( arms[ 0 ].result.error().is_incomplete() );
    SYMSALA_CHECK( !f.state.path_cond.known_feasible() );
    f.check_queries( 1 );

    f.faults.unknown = false;
    SYMSALA_CHECK( f.memory( f.state )[ 0 ].result.has_value() );
    SYMSALA_CHECK( f.state.path_cond.known_feasible() );
    SYMSALA_CHECK( f.memory( f.state )[ 0 ].result.has_value() );
    f.check_queries( 2 );
}

SYMSALA_TEST( memory_never_reuses_a_proof_for_a_different_guard )
{
    PathFeasibilityFixture f;

    f.state.path_cond.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
    SYMSALA_CHECK( f.feasible( f.state.path_cond ) );
    f.faults.unknown = true;
    const auto arms = f.guarded_memory( f.ctx.fresh( "guard", f.ctx.bool_sort() ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );
    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK( !arm.result.has_value() );
        SYMSALA_CHECK( arm.result.error().is_incomplete() );
        SYMSALA_CHECK( arm.state->path_cond.constraints().size() == 1 );
    }
    f.check_queries( 3 );
}

} // namespace sala::sym::test
