#include "exec/fixture/path_fact_branch.hpp"
#include "fixture/combinations.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( certified_identity_and_negation_elide_whole_branch )
{
    const std::array truth_values = { false, true };
    for_subtests( combinations( truth_values ), [ & ]( const bool truth )
    {
        PathFactBranchFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        f.state->path_cond.add( truth ? a : !a );
        f.certify( f.state->path_cond );
        const auto before = f.faults.checks;
        f.check_single( f.branch( *f.state, a ), *f.state, truth ? 2 : 1 );
        f.check_delta( before );
        const auto repeated = f.faults.checks;
        f.check_single( f.branch( *f.state, !a ), *f.state, truth ? 1 : 2 );
        f.check_delta( repeated );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( entailed_guard )
{
    const std::array inverted = { false, true };
    for_subtests( combinations( inverted ),
        [ & ]( bool invert )
    {
        PathFactBranchFixture f;

        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        const auto guard = ( a || b ).simplify();
        const auto condition = invert ? !guard : guard;
        const auto split = f.branch( *f.state, a );
        SYMSALA_CHECK_EQUAL( {
            .actual = split.size(),
            .expected = 2u
        } );
        auto &positive = *split[ 1 ].state;
        auto &negative = *split[ 0 ].state;

        f.check_single( f.branch( positive, condition ),
            positive, invert ? 1u : 2u );

        SYMSALA_CHECK_EQUAL( {
            .actual = positive.path_cond.constraints().size(),
            .expected = 1u
        } );
        const auto proof = f.queries.must_be_true( guard,
            positive.path_cond.constraints() );
        SYMSALA_CHECK( proof.has_value() );
        SYMSALA_CHECK( proof.value() );

        const auto before = f.faults.checks;
        f.check_single( f.branch( positive, !condition ),
            positive, invert ? 2u : 1u );
        f.check_delta( before );

        // Under !a the same guard depends on b: the sibling must still fork.
        SYMSALA_CHECK_EQUAL( {
            .actual = f.branch( negative, guard ).size(),
            .expected = 2u
        } );
    } );
}

SYMSALA_TEST( entailed_fact_bound )
{
    PathFactBranchFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    auto &path = f.state->path_cond;
    path.add( a );
    f.certify( path );

    std::vector< Expr > facts;
    for ( u32 i = 0; i < 9; ++i )
    {
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        facts.push_back( ( a || b ).simplify() );
        f.check_single( f.branch( *f.state, facts.back() ), *f.state, 2 );
    }

    SYMSALA_CHECK( !path.known_truth( facts.front() ).has_value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = path.known_truth( facts[ 1 ] ),
        .expected = opt< bool >{ true }
    } );

    const auto before = f.faults.checks;
    f.check_single( f.branch( *f.state, facts.front() ), *f.state, 2 );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.checks - before,
        .expected = 1u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = path.constraints().size(),
        .expected = 1u
    } );
}

SYMSALA_TEST( unproved_and_contradictory_paths_use_solver )
{
    const std::array contradictions = { false, true };
    for_subtests( combinations( contradictions ), [ & ]( const bool contradictory )
    {
        PathFactBranchFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        f.state->path_cond.add( a );
        if ( contradictory )
            f.state->path_cond.add( !a );
        SYMSALA_CHECK( !f.state->path_cond.known_feasible() );
        const auto arms = f.branch( *f.state, a );
        if ( contradictory )
        {
            SYMSALA_CHECK( arms.empty() );
            SYMSALA_CHECK( !f.state->path_cond.known_feasible() );
            SYMSALA_CHECK( f.state->status() == exec::State::Status::Infeasible );
        }
        else
            f.check_single( arms, *f.state, 2 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.checks,
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( bounded_conjunct_hit_and_identity_miss )
{
    const std::array indices = { 7u, 8u };
    for_subtests( combinations( indices ), [ & ]( const u32 index )
    {
        PathFactBranchFixture f;
        std::vector< Expr > facts;
        for ( u32 i = 0; i < 9; ++i )
            facts.push_back( f.ctx.fresh( "fact", f.ctx.bool_sort() ) );
        f.state->path_cond.add( f.ctx.make( Expr::Op::And, facts ) );
        f.certify( f.state->path_cond );
        const auto before = f.faults.checks;
        f.check_single( f.branch( *f.state, facts[ index ] ), *f.state, 2 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.checks - before,
            .expected = index == 7 ? 0u : 1u,
        } );
    } );
}

SYMSALA_TEST( queried_bounded_conjunction_and_partial_miss )
{
    const std::array counts = { 8u, 9u };
    for_subtests( combinations( counts ), [ & ]( const u32 count )
    {
        PathFactBranchFixture f;
        std::vector< Expr > facts;
        for ( u32 i = 0; i < count; ++i )
            facts.push_back( f.ctx.fresh( "fact", f.ctx.bool_sort() ) );
        f.state->path_cond.add( f.ctx.make( Expr::Op::And,
            view< Expr >( facts.data(), 8 ) ) );
        f.certify( f.state->path_cond );
        const auto conjunction = f.ctx.make( Expr::Op::And, facts );
        const auto before = f.faults.checks;
        const auto arms = f.branch( *f.state, !conjunction );
        if ( count == 8 )
        {
            f.check_single( arms, *f.state, 1 );
            f.check_delta( before );
        }
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = arms.size(),
                .expected = 2u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.faults.checks - before,
                .expected = 2u,
            } );
        }
    } );
}

SYMSALA_TEST( copied_certificate_isolated_and_cross_context_rejected )
{
    PathFactBranchFixture f;
    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.state->path_cond.add( a );
    f.certify( f.state->path_cond );
    auto &copy = f.states.fork( *f.state );
    f.state->path_cond.add( !a );
    const auto before = f.faults.checks;
    f.check_single( f.branch( copy, a ), copy, 2 );
    f.check_delta( before );
    SYMSALA_CHECK( !f.state->path_cond.known_feasible() );
    smt::Context other( smt::ProviderKind::Z3 );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.branch( copy, other.terms().fresh( "foreign", other.terms().bool_sort() ) ) );
    exec::PathCond foreign;
    foreign.add( other.terms().TRUE );
    copy.path_cond = foreign;
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.branch( copy, a ) );
}

SYMSALA_TEST( stale_prefix_after_known_branch_then_unknown_sibling )
{
    PathFactBranchFixture f;
    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const auto c = f.ctx.fresh( "c", f.ctx.bool_sort() );
    // Leave the reusable solver with a prefix incompatible with the selected path.
    exec::PathCond old;
    old.add( !a );
    old.add( !b );
    old.add( !c );
    const auto old_query = f.queries.check_branch( c, old );
    SYMSALA_CHECK( old_query[ 0 ].result.has_value() );
    SYMSALA_CHECK( old_query[ 0 ].result.value() );
    f.state->path_cond.add( a );
    f.state->path_cond.add( b );
    // Use a separate Queries instance so certification cannot refresh the stale prefix.
    exec::Queries certifier( f.owner.solvers(), f._stats.solver );
    const auto sat = certifier.may_be_true_on_path( f.ctx.TRUE, f.state->path_cond );
    SYMSALA_CHECK( sat.has_value() );
    SYMSALA_CHECK( sat.value() );
    const auto before = f.faults.checks;
    f.check_single( f.branch( *f.state, a ), *f.state, 2 );
    f.check_delta( before );
    const auto unknown_before = f.faults.checks;
    const auto arms = f.branch( *f.state, c );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.checks - unknown_before,
        .expected = 2u,
    } );
    for ( const auto &arm : arms )
    {
        SYMSALA_CHECK( !arm.failure );
        const auto proof = f.queries.must_be_true( a && b,
            arm.state->path_cond.constraints() );
        SYMSALA_CHECK( proof.has_value() );
        SYMSALA_CHECK( proof.value() );

        const auto feasible = f.queries.may_be_true( f.ctx.TRUE,
            arm.state->path_cond.constraints() );
        SYMSALA_CHECK( feasible.has_value() );
        SYMSALA_CHECK( feasible.value() );
    }
}

SYMSALA_TEST( unknown_and_failure_fallback_preserves_outcomes )
{
    const std::array failures = { false, true };
    for_subtests( combinations( failures ), [ & ]( const bool fail )
    {
        PathFactBranchFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        f.state->path_cond.add( a );
        f.certify( f.state->path_cond );
        const auto before = f.faults.checks;
        if ( fail )
            f.faults.stage = QueryStage::Check;
        else
            f.faults.unknown_at = before + 1;
        const auto arms = f.branch( *f.state, b );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( arms[ 0 ].failure.has_value() );
        SYMSALA_CHECK( !arms[ 1 ].failure );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].failure->kind,
            .expected = fail ? mem::IncompleteKind::SolverFailure
                : mem::IncompleteKind::SolverUnknown,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state->path_cond.constraints().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 1 ].state->path_cond.constraints().size(),
            .expected = 2u,
        } );
    } );
}

} // namespace sala::sym::test
