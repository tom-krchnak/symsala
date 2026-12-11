#include "exec/fixture/query_failure.hpp"
#include "exec/path_cond.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( branch_queries_own_prefix_reuse )
{
    const std::array assumption_modes = { false, true };

    for_subtests( combinations( assumption_modes ), [ & ]( const bool assumptions )
    {
        u32 resets = 0, additions = 0;
        QueryFailureFixture f;
        f.faults.assumptions = assumptions;
        const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
        const auto prefix = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
        exec::PathCond path;
        path.add( prefix );
        f.faults.before_stage = [ & ]( const QueryStage stage )
        {
            resets += stage == QueryStage::Reset;
            additions += stage == QueryStage::Add;
        };

        const auto arms = f.queries.check_branch( condition, path );

        SYMSALA_CHECK( arms[ 0 ].result.has_value() );
        SYMSALA_CHECK( arms[ 0 ].result.value() );
        SYMSALA_CHECK( arms[ 1 ].result.has_value() );
        SYMSALA_CHECK( arms[ 1 ].result.value() );
        SYMSALA_CHECK( arms[ 0 ].guard.identical( ( !condition ).simplify() ) );
        SYMSALA_CHECK( arms[ 1 ].guard.identical( condition ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.checks,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = resets,
            .expected = assumptions ? 1u : 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = additions,
            .expected = assumptions ? 1u : 4u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = path.constraints().size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( path.known_feasible() );
    } );
}

SYMSALA_TEST( branch_queries_reload_after_arm_failure )
{
    const std::array assumption_modes = { false, true };
    const std::array stages = { QueryStage::PrepareCheck, QueryStage::Check,
        QueryStage::FinishCheck };
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };
    const std::array failed_arms = { 0u, 1u };

    for_subtests( combinations( assumption_modes, stages, kinds, failed_arms ),
        [ & ]( const bool assumptions, const QueryStage stage,
            const auto kind, const u32 failed )
    {
        u32 resets = 0;
        QueryFailureFixture f;
        f.faults.assumptions = assumptions;
        const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
        exec::PathCond path;
        path.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
        f.faults.stage = stage;
        f.faults.kind = kind;
        f.faults.skip = failed;
        f.faults.before_stage = [ & ]( const QueryStage current )
        {
            resets += current == QueryStage::Reset;
        };

        const auto arms = f.queries.check_branch( condition, path );

        f.check_failure( arms[ failed ].result, kind );
        SYMSALA_CHECK( arms[ 1 - failed ].result.has_value() );
        SYMSALA_CHECK( arms[ 1 - failed ].result.value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = resets,
            .expected = assumptions && failed == 1 ? 1u : 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = path.constraints().size(),
            .expected = 1u
        } );
        f.check_recovered();
    } );
}

SYMSALA_TEST( branch_queries_reload_after_unknown_arm )
{
    const std::array assumption_modes = { false, true };
    const std::array unknown_arms = { 0u, 1u };

    for_subtests( combinations( assumption_modes, unknown_arms ),
        [ & ]( const bool assumptions, const u32 unknown )
    {
        u32 resets = 0;
        QueryFailureFixture f;
        f.faults.assumptions = assumptions;
        const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
        exec::PathCond path;
        path.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
        f.faults.unknown_at = unknown + 1;
        f.faults.reason = "timeout";
        f.faults.before_stage = [ & ]( const QueryStage stage )
        {
            resets += stage == QueryStage::Reset;
        };

        const auto arms = f.queries.check_branch( condition, path );

        f.check_failure( arms[ unknown ].result,
            exec::QueryFailureKind::Timeout );

        SYMSALA_CHECK( arms[ 1 - unknown ].result.has_value() );
        SYMSALA_CHECK( arms[ 1 - unknown ].result.value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = resets,
            .expected = assumptions && unknown == 1 ? 1u : 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 2u
        } );
        f.check_recovered();
    } );
}

SYMSALA_TEST( branch_queries_do_not_reuse_an_intervening_query )
{
    QueryFailureFixture f;
    f.faults.assumptions = true;
    const auto condition = f.ctx.fresh( "condition", f.ctx.bool_sort() );
    const auto prefix = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
    exec::PathCond first, second;
    first.add( prefix );
    second.add( !prefix );

    const auto initial = f.queries.check_branch( condition, first );
    SYMSALA_CHECK( initial[ 0 ].result.value() );
    SYMSALA_CHECK( initial[ 1 ].result.value() );
    const auto inconsistent = f.queries.may_be_true( f.ctx.FALSE );
    SYMSALA_CHECK( inconsistent.has_value() );
    SYMSALA_CHECK( !inconsistent.value() );

    const auto before = f.faults.checks;
    const auto cached = f.queries.check_branch( prefix, first );
    SYMSALA_CHECK( !cached[ 0 ].result.value() );
    SYMSALA_CHECK( cached[ 1 ].result.value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.checks,
        .expected = before
    } );

    const auto changed = f.queries.check_branch( condition, second );
    SYMSALA_CHECK( changed[ 0 ].result.value() );
    SYMSALA_CHECK( changed[ 1 ].result.value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.checks - before,
        .expected = 2u
    } );
}

SYMSALA_TEST( branch_query_validation_precedes_certificates )
{
    QueryFailureFixture f;
    smt::Context other( smt::ProviderKind::Z3 );
    exec::PathCond path, foreign;
    path.add( f.ctx.TRUE );
    foreign.add( other.terms().TRUE );

    const std::array conditions = {
        Expr{}, f.ctx.bv_one( 1 ), other.terms().TRUE };

    for_subtests( combinations( conditions ),
        [ & ]( const Expr &condition )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.check_branch( condition, path ) );
    } );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.queries.check_branch( f.ctx.TRUE, foreign ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.checks,
        .expected = 0u
    } );
}

} // namespace sala::sym::test
