#include "framework.hpp"
#include "fixture/query_failure.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( execution_query_failures )
{
    subtest( "tuple_failures_do_not_return_partial_models", []
    {
        for ( const auto stage : { QueryStage::PrepareTerms,
            QueryStage::Model, QueryStage::Eval } )
        {
            QueryFailureFixture f;

            f.faults.stage = stage;
            f.faults.kind = exec::QueryFailureKind::Failure;
            const std::array terms{ f.ctx.bv_val( 7, 32 ), f.ctx.bv_val( 9, 32 ) };

            f.failure( f.queries.get_values( terms ), exec::QueryFailureKind::Failure );
            f.recovered();
        }

        QueryFailureFixture f;
        f.faults.unknown = true;
        f.faults.reason = "timeout";

        f.failure( f.queries.get_values( {} ), exec::QueryFailureKind::Timeout );
    } );

    subtest( "smt_exceptions_share_the_core_error_base", []
    {
        SYMSALA_CHECK_THROWS_AS( throw smt::BackendFailure( "backend failed" ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( throw smt::Unsupported( "unsupported term" ), exc::Error );

        const smt::BackendFailure failure( "backend failed" );
        const std::string message = failure.what();
        SYMSALA_CHECK( message.find( __FILE__ ) != std::string::npos );
        SYMSALA_CHECK( message.find( "SMT backend failure: backend failed" )
            != std::string::npos );
    } );

    subtest( "failure_conversion_preserves_kind_and_reason", []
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

                SYMSALA_CHECK_EQUAL( incomplete.kind, reason );
                SYMSALA_CHECK_EQUAL( incomplete.reason, text );
                SYMSALA_CHECK_EQUAL( failure.reason, text );
            }
        }
    } );

    for ( const auto &reason : { "unknown test", "timeout", "" } )
    {
        subtest( std::string( "unknown_status_" ) + reason, [ = ]
        {
            QueryFailureFixture f;
            f.faults.unknown = true;
            f.faults.reason = reason;
            const auto kind = f.faults.reason == "timeout"
                ? exec::QueryFailureKind::Timeout : exec::QueryFailureKind::Unknown;
            const auto yes = f.ctx.bool_val( true );

            f.failure( f.queries.may_be_true( yes ), kind );
            f.failure( f.queries.must_be_true( yes ), kind );
            f.failure( f.queries.get_value( f.ctx.bv_val( 7, 8 ) ), kind );

            SYMSALA_CHECK_EQUAL( f.faults.models, 0u );
            SYMSALA_CHECK_EQUAL( f.faults.finished, 3u );

            const u64 expected = Statistics::enabled ? 3 : 0;
            const auto &stats = f._stats.solver;
            SYMSALA_CHECK_EQUAL( stats.queries, expected );
            SYMSALA_CHECK_EQUAL( stats.sat, 0u );
            SYMSALA_CHECK_EQUAL( stats.unsat, 0u );
            SYMSALA_CHECK_EQUAL( stats.unknown,
                kind == exec::QueryFailureKind::Unknown ? expected : 0 );
            SYMSALA_CHECK_EQUAL( stats.timeouts,
                kind == exec::QueryFailureKind::Timeout ? expected : 0 );
            SYMSALA_CHECK_EQUAL( stats.failures, 0u );

            f.recovered();
        } );
    }

    for ( const auto kind : { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure } )
    {
        const auto prefix = kind == exec::QueryFailureKind::Unsupported
            ? std::string( "unsupported_" ) : std::string( "failure_" );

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

                    f.failure( action(), kind );

                    const bool check_faults = stage == QueryStage::PrepareCheck
                        || stage == QueryStage::Check
                        || stage == QueryStage::FinishCheck
                        || stage == QueryStage::ReasonUnknown;

                    if ( check_faults )
                        SYMSALA_CHECK( f.faults.finished > finished );

                    f.recovered();
                };

                check( [ & ] { return f.queries.may_be_true( yes, assumptions ); } );
                check( [ & ] { return f.queries.must_be_true( yes, assumptions ); } );
                check( [ & ] { return f.queries.get_value( value, assumptions ); } );
            } );
        }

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

                f.failure( f.queries.get_value( f.ctx.bv_val( 7, 8 ) ), kind );

                const u64 expected = Statistics::enabled ? 1 : 0;
                const auto &stats = f._stats.solver;
                SYMSALA_CHECK_EQUAL( stats.queries, expected );
                SYMSALA_CHECK_EQUAL( stats.sat, 0u );
                SYMSALA_CHECK_EQUAL( stats.unsupported,
                    kind == exec::QueryFailureKind::Unsupported ? expected : 0 );
                SYMSALA_CHECK_EQUAL( stats.failures,
                    kind == exec::QueryFailureKind::Failure ? expected : 0 );
                f.recovered();
            } );
        }

        subtest( prefix + "must_query_negation", [ = ]
        {
            QueryFailureFixture f;
            const auto predicate = f.ctx.fresh( "predicate", f.ctx.bool_sort() );
            f.faults.stage = QueryStage::Make;
            f.faults.kind = kind;

            f.failure( f.queries.must_be_true( predicate ), kind );
            f.recovered();
        } );
    }

    subtest( "partially_added_assumptions_do_not_leak_after_failure", []
    {
        QueryFailureFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        const std::array assumptions{ a, b, !a };
        f.faults.stage = QueryStage::Add;
        f.faults.skip = 1;

        f.failure( f.queries.may_be_true( f.ctx.bool_val( true ), assumptions ),
            exec::QueryFailureKind::Failure );
        const auto result = f.queries.may_be_true( !a );

        SYMSALA_CHECK( result.has_value() && result.value() );
    } );

    subtest( "context_rejects_an_empty_provider", []
    {
        auto empty = ptr< smt::backend::Provider >{};
        SYMSALA_CHECK_THROWS_AS( smt::Context( std::move( empty ) ), exc::Error );
    } );
}

} // namespace sala::sym::test
