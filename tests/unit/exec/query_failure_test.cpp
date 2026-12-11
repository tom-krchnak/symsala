#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/query_failure.hpp"
#include "utils/string.hpp"

#include <array>

namespace sala::sym::test
{

SYMSALA_TEST( atomic_tuple_failure )
{
    for ( const auto stage : { QueryStage::PrepareTerms,
        QueryStage::Model, QueryStage::Eval } )
    {
        QueryFailureFixture f;

        f.faults.stage = stage;
        f.faults.kind = exec::QueryFailureKind::Failure;
        const std::array terms{ f.ctx.bv_val( 7, 32 ), f.ctx.bv_val( 9, 32 ) };

        f.check_failure( f.queries.get_values( terms ), exec::QueryFailureKind::Failure );
        f.check_recovered();
    }

    QueryFailureFixture f;

    f.faults.unknown = true;
    f.faults.reason = "timeout";

    f.check_failure( f.queries.get_values( {} ), exec::QueryFailureKind::Timeout );
}

SYMSALA_TEST( smt_error_base )
{
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        throw smt::BackendFailure( "backend failed" ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        throw smt::Unsupported( "unsupported term" ) );

    const smt::BackendFailure failure( "backend failed" );
    const std::string message = failure.what();

    SYMSALA_CHECK( util::contains( message, __FILE__ ) );
    SYMSALA_CHECK( util::contains( message, "SMT backend failure: backend failed" ) );
}

SYMSALA_TEST( failure_conversion )
{
    using Kind = exec::QueryFailureKind;
    using Reason = mem::IncompleteKind;

    constexpr std::array cases =
    {
        std::pair{ Kind::Unknown, Reason::SolverUnknown },
        std::pair{ Kind::Timeout, Reason::SolverTimeout },
        std::pair{ Kind::Unsupported, Reason::Unsupported },
        std::pair{ Kind::Failure, Reason::SolverFailure }
    };

    for ( const auto &[ kind, reason ] : cases )
    {
        for ( const auto &text : { "", "original backend reason" } )
        {
            const exec::QueryFailure failure{ kind, text };
            const auto incomplete = exec::to_incomplete( failure );

            SYMSALA_CHECK_EQUAL( {
                .actual = incomplete.kind,
                .expected = reason,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = incomplete.reason,
                .expected = text,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = failure.reason,
                .expected = text,
            } );
        }
    }
}

SYMSALA_TEST( unknown_status )
{
    for ( const auto &reason : { "unknown test", "timeout", "" } )
    {
        subtest( std::string( "unknown_status_" ) + reason, [ = ]
        {
            QueryFailureFixture f;

            f.faults.unknown = true;
            f.faults.reason = reason;
            const auto kind = f.faults.reason == "timeout"
                ? exec::QueryFailureKind::Timeout
                : exec::QueryFailureKind::Unknown;
            const auto yes = f.ctx.bool_val( true );

            f.check_failure( f.queries.may_be_true( yes ), kind );
            f.check_failure( f.queries.must_be_true( yes ), kind );
            f.check_failure( f.queries.get_value( f.ctx.bv_val( 7, 8 ) ), kind );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.faults.models,
                .expected = 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.faults.finished,
                .expected = 3u,
            } );

            const u64 expected = statistics_count( 3 );
            const auto &stats = f._stats.solver;

            SYMSALA_CHECK_EQUAL( {
                .actual = stats.queries,
                .expected = expected,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = stats.sat,
                .expected = 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = stats.unsat,
                .expected = 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = stats.unknown,
                .expected = kind == exec::QueryFailureKind::Unknown
                    ? expected
                    : 0,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = stats.timeouts,
                .expected = kind == exec::QueryFailureKind::Timeout
                    ? expected
                    : 0,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = stats.failures,
                .expected = 0u,
            } );

            f.check_recovered();
        } );
    }
}

SYMSALA_TEST( backend_recovery )
{
    for ( const auto kind : { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure } )
    {
        const auto prefix = kind == exec::QueryFailureKind::Unsupported
            ? std::string( "unsupported_" )
            : std::string( "failure_" );

        constexpr std::array cases =
        {
            std::pair{ QueryStage::Reset, "reset" },
            std::pair{ QueryStage::Add, "add" },
            std::pair{ QueryStage::PrepareCheck, "prepare_check" },
            std::pair{ QueryStage::Check, "check" },
            std::pair{ QueryStage::FinishCheck, "finish_check" },
            std::pair{ QueryStage::ReasonUnknown, "reason_unknown" }
        };

        for ( const auto &[ stage, name ] : cases )
        {
            subtest( prefix + name, [ = ]
            {
                QueryFailureFixture f;

                const auto yes = f.ctx.bool_val( true );
                const auto value = f.ctx.bv_val( 7, 8 );
                const std::array assumptions{ yes };

                const auto check = [ & ]( auto action )
                {
                    f.faults.stage = stage;
                    f.faults.kind = kind;
                    f.faults.unknown = stage == QueryStage::ReasonUnknown;
                    const auto finished = f.faults.finished;

                    f.check_failure( action(), kind );

                    const bool check_faults = stage == QueryStage::PrepareCheck
                        || stage == QueryStage::Check
                        || stage == QueryStage::FinishCheck
                        || stage == QueryStage::ReasonUnknown;

                    if ( check_faults )
                        SYMSALA_CHECK( f.faults.finished > finished );

                    f.check_recovered();
                };

                check( [ & ] { return f.queries.may_be_true( yes, assumptions ); } );
                check( [ & ] { return f.queries.must_be_true( yes, assumptions ); } );
                check( [ & ] { return f.queries.get_value( value, assumptions ); } );
            } );
        }
    }
}

SYMSALA_TEST( model_recovery )
{
    for ( const auto kind : { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure } )
    {
        const auto prefix = kind == exec::QueryFailureKind::Unsupported
            ? std::string( "unsupported_" )
            : std::string( "failure_" );

        for ( const auto &[ stage, name ] : {
            std::pair{ QueryStage::PrepareTerms, "prepare_model_terms" },
            std::pair{ QueryStage::Model, "model" },
            std::pair{ QueryStage::Eval, "eval" } } )
        {
            subtest( prefix + name, [ = ]
            {
                QueryFailureFixture f;

                f.faults.stage = stage;
                f.faults.kind = kind;

                f.check_failure( f.queries.get_value( f.ctx.bv_val( 7, 8 ) ), kind );

                const u64 expected = statistics_count( 1 );
                const auto &stats = f._stats.solver;

                SYMSALA_CHECK_EQUAL( {
                    .actual = stats.queries,
                    .expected = expected,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = stats.sat,
                    .expected = 0u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = stats.unsupported,
                    .expected = kind == exec::QueryFailureKind::Unsupported
                        ? expected
                        : 0,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = stats.failures,
                    .expected = kind == exec::QueryFailureKind::Failure
                        ? expected
                        : 0,
                } );
                f.check_recovered();
            } );
        }
    }
}

SYMSALA_TEST( must_negation )
{
    for ( const auto kind : { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure } )
    {
        const auto prefix = kind == exec::QueryFailureKind::Unsupported
            ? std::string( "unsupported_" )
            : std::string( "failure_" );

        subtest( prefix + "must_query_negation", [ = ]
        {
            QueryFailureFixture f;

            const auto predicate = f.ctx.fresh( "predicate", f.ctx.bool_sort() );
            f.faults.stage = QueryStage::Make;
            f.faults.kind = kind;

            f.check_failure( f.queries.must_be_true( predicate ), kind );
            f.check_recovered();
        } );
    }
}

SYMSALA_TEST( partial_assumption_cleanup )
{
    QueryFailureFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const std::array assumptions{ a, b, !a };
    f.faults.stage = QueryStage::Add;
    f.faults.skip = 1;

    f.check_failure( f.queries.may_be_true( f.ctx.bool_val( true ), assumptions ),
        exec::QueryFailureKind::Failure );

    const auto result = f.queries.may_be_true( !a );
    SYMSALA_CHECK( result.has_value() );
    SYMSALA_CHECK( result.value() );
}

SYMSALA_TEST( automatic_check_lifecycle )
{
    const std::array assumption_modes = { false, true };

    for_subtests( combinations( assumption_modes ), [ & ]( const bool assuming )
    {
        QueryFailureFixture f;
        f.faults.assumptions = true;
        auto solver = f.owner.solvers().create();
        const auto status = assuming
            ? solver.check_assuming( f.ctx.TRUE )
            : solver.check();

        SYMSALA_CHECK_EQUAL( {
            .actual = status,
            .expected = smt::SolverStatus::SAT
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( automatic_check_failure_cleanup )
{
    const std::array assumption_modes = { false, true };
    const std::array stages = { QueryStage::PrepareCheck, QueryStage::Check,
        QueryStage::FinishCheck };
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( assumption_modes, stages, kinds ),
        [ & ]( const bool assuming, const QueryStage stage, const auto kind )
    {
        QueryFailureFixture f;
        f.faults.assumptions = true;
        auto solver = f.owner.solvers().create();
        const auto check = [ & ]
        {
            return assuming
            ? solver.check_assuming( f.ctx.TRUE )
            : solver.check();
        };

        f.faults.stage = stage;
        f.faults.kind = kind;

        if ( kind == exec::QueryFailureKind::Unsupported )
            SYMSALA_CHECK_THROWS_AS( smt::Unsupported, check() );
        else
            SYMSALA_CHECK_THROWS_AS( smt::BackendFailure, check() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 1u
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = check(),
            .expected = smt::SolverStatus::SAT
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 2u
        } );
    } );
}

SYMSALA_TEST( explicit_check_sessions_remain_caller_owned )
{
    const std::array assumption_modes = { false, true };
    const std::array failures = { false, true };

    for_subtests( combinations( assumption_modes, failures ),
        [ & ]( const bool assuming, const bool fail )
    {
        QueryFailureFixture f;
        f.faults.assumptions = true;
        auto solver = f.owner.solvers().create();
        const auto check = [ & ]
        {
            return assuming
                ? solver.check_assuming( f.ctx.TRUE )
                : solver.check();
        };
        solver.prepare_check();
        solver.prepare_check();
        if ( fail )
        {
            f.faults.stage = QueryStage::Check;
            SYMSALA_CHECK_THROWS_AS( smt::BackendFailure, check() );
        }
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = check(),
                .expected = smt::SolverStatus::SAT
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = check(),
                .expected = smt::SolverStatus::SAT
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 0u
        } );

        solver.finish_check();
        solver.finish_check();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = check(),
            .expected = smt::SolverStatus::SAT
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.prepared,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 2u
        } );
    } );
}

SYMSALA_TEST( prepared_session_is_finished_on_destruction )
{
    QueryFailureFixture f;
    f.faults.assumptions = true;
    {
        auto solver = f.owner.solvers().create();
        solver.prepare_check();
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check_assuming( f.ctx.TRUE ),
            .expected = smt::SolverStatus::SAT,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.finished,
            .expected = 0u
        } );
    }
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.finished,
        .expected = 1u
    } );
}

SYMSALA_TEST( empty_provider )
{
    auto empty = ptr< smt::backend::Provider >{};

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        smt::Context( std::move( empty ) ) );
}

} // namespace sala::sym::test
