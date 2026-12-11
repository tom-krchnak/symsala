#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/trace.hpp"

#include <array>
#include <set>
#include <sstream>


namespace sala::sym::test
{

SYMSALA_TEST( event_window_boundaries_and_original_ordinals )
{
    const std::array skip_cases = { 0u, 1u, 3u, 4u, 5u };
    const std::array limit_cases = { 1u, 2u, 4u, 5u };

    for_subtests( combinations( skip_cases, limit_cases ),
        [ & ]( u64 skip, u64 limit )
    {
        TraceFixture f;

        f.enable( limit );
        f.config.trace.skip_events = skip;
        Program program( f.program );
        trace::Recorder recorder( f.config.trace, program, "dfs" );

        for ( u32 i = 0; i < 4; ++i )
        {
            exec::State state( i, mem::State{} );
            recorder.created( state );
        }

        recorder.finish( "exhausted", Statistics{} );
        SYMSALA_CHECK( !recorder.error() );

        const auto records = f.records();
        const auto skipped = std::min< u64 >( skip, 4 );
        const auto captured = std::min( limit, 4 - skipped );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.size(),
            .expected = captured + 2,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.front().at( "version" ).as_int64(),
            .expected = 2,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.front().at( "partial_history" ).as_bool(),
            .expected = skip != 0,
        } );

        for ( u64 i = 0; i < captured; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = records[ i + 1 ].at( "event" ).as_string(),
                .expected = std::to_string( skip + i + 1 ),
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = records[ i + 1 ].at( "state" ).as_string(),
                .expected = std::to_string( skip + i ),
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = records.back().at( "skipped_events" ).as_string(),
            .expected = std::to_string( skipped ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.back().at( "observed_events" ).as_string(),
            .expected = "4",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.back().at( "events" ).as_string(),
            .expected = std::to_string( captured ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.back().at( "truncated" ).as_bool(),
            .expected = 4 - skipped > limit,
        } );
    } );
}

SYMSALA_TEST( query_pairs_cross_window_boundaries_explicitly )
{
    const std::array skip_cases = { 0u, 1u, 2u, 3u, 4u, 5u };
    const std::array limit_cases = { 1u, 2u, 3u, 4u };

    for_subtests( combinations( skip_cases, limit_cases ),
        [ & ]( u64 skip, u64 limit )
    {
        TraceFixture f;

        f.enable( limit );
        f.config.trace.skip_events = skip;
        Program program( f.program );
        QueryFailureFixture q;
        trace::Recorder recorder( f.config.trace, program, "dfs" );
        q.queries.observe( &recorder );
        SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).value() );
        SYMSALA_CHECK( !q.queries.may_be_true( q.ctx.FALSE ).value() );

        q.queries.observe( nullptr );
        recorder.finish( "exhausted", q._stats );
        SYMSALA_CHECK( !recorder.error() );

        const auto records = f.records();
        std::set< std::string > starts;
        for ( u64 i = 1; i + 1 < records.size(); ++i )
        {
            const auto ordinal = skip + i;
            const auto id = std::to_string( ( ordinal + 1 ) / 2 );
            const bool start = ordinal % 2 != 0;
            const auto &record = records[ i ];

            SYMSALA_CHECK( trace_type( record, start
                ? "query_start" : "query_end" ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = record.at( "event" ).as_string(),
                .expected = std::to_string( ordinal ),
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = record.at( "query" ).as_string(),
                .expected = id,
            } );

            if ( start )
                starts.insert( id );
            else
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = record.at( "start_recorded" ).as_bool(),
                    .expected = starts.contains( id ),
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = record.at( "outcome" ).as_string(),
                    .expected = ordinal == 2 ? "true" : "false",
                } );
            }
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = records.back().at( "observed_events" ).as_string(),
            .expected = "4",
        } );
    } );
}

SYMSALA_TEST( query_start_is_visible_before_solver_action_and_survives_interruption )
{
    TraceFixture f;

    f.enable();
    Program program( f.program );
    QueryFailureFixture q;
    trace::Recorder recorder( f.config.trace, program, "dfs" );
    q.queries.observe( &recorder );

    std::string pending;
    q.faults.before_stage = [ & ]( QueryStage stage )
    {
        if ( stage == QueryStage::Check )
        {
            pending = read_text( f.config.trace.file );
            throw std::runtime_error( "interrupted query" );
        }
    };
    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        q.queries.may_be_true( q.ctx.TRUE ) );

    std::istringstream input( pending );
    std::string line;
    TraceRecords prefix;
    while ( std::getline( input, line ) )
        prefix.push_back( boost::json::parse( line ).as_object() );

    SYMSALA_CHECK_EQUAL( {
        .actual = prefix.size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK( trace_type( prefix.back(), "query_start" ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = prefix.back().at( "query" ).as_string(),
        .expected = "1",
    } );

    q.faults.before_stage = {};
    SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).value() );

    q.queries.observe( nullptr );
    recorder.finish( "failed", q._stats, "interrupted query, then recovered" );
    const auto records = f.records();

    SYMSALA_CHECK_EQUAL( {
        .actual = trace_count( records, "query_start" ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = trace_count( records, "query_end" ),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = records[ 3 ].at( "query" ).as_string(),
        .expected = "2",
    } );
    SYMSALA_CHECK( !recorder.error() );
}

SYMSALA_TEST( skipped_and_post_budget_events_do_not_inspect_terms )
{
    const std::array skip_cases = { false, true };

    for_subtests( combinations( skip_cases ), [ & ]( const bool skip )
    {
        TraceFixture f;

        f.enable( 1 );
        f.config.trace.skip_events = skip ? 1 : 0;
        Program program( f.program );
        trace::Recorder recorder( f.config.trace, program, "dfs" );

        if ( !skip )
        {
            exec::State state( 0, mem::State{} );
            recorder.created( state );
        }

        const std::array< Expr, 1 > invalid{};
        const auto token = recorder.query_started(
            exec::QueryKind::GetValue, invalid, 0 );
        SYMSALA_CHECK( !token.start_recorded );
        SYMSALA_CHECK( !recorder.error() );

        recorder.finish( "exhausted", Statistics{} );
        SYMSALA_CHECK( !recorder.error() );
    } );
}

SYMSALA_TEST( windowed_execution_preserves_results_counts_and_reclamation )
{
    for_subtests( combinations( pointer_widths ), [ & ]( u32 bits )
    {
        TraceFixture baseline( bits );
        TraceFixture window( bits );

        window.enable( 7, 64 );
        window.config.trace.skip_events = 10;
        auto off = baseline.plain_executor();
        auto on = window.plain_executor();

        SYMSALA_CHECK_EQUAL( {
            .actual = on.run(),
            .expected = off.run(),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = on.num_states(),
            .expected = off.num_states(),
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = on.num_live_states(),
            .expected = 0
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = off.num_live_states(),
            .expected = 0
        } );

        for ( const auto status : { exec::State::Status::Completed,
            exec::State::Status::Error, exec::State::Status::Incomplete } )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = on.summary().count( status ),
                .expected = off.summary().count( status ),
            } );
        }

        if constexpr ( Statistics::enabled )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = on.statistics().eval.instructions,
                .expected = off.statistics().eval.instructions,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = on.statistics().solver.queries,
                .expected = off.statistics().solver.queries,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = on.statistics().exec.forks,
                .expected = off.statistics().exec.forks,
            } );
        }

        const auto records = window.records();
        SYMSALA_CHECK_EQUAL( {
            .actual = records.size(),
            .expected = 9u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records[ 1 ].at( "event" ).as_string(),
            .expected = "11",
        } );
        SYMSALA_CHECK( records.back().at( "truncated" ).as_bool() );
        SYMSALA_CHECK( !on.trace_error() );
    } );
}

SYMSALA_TEST( cumulative_progress_counts_queries_outside_the_window )
{
    const std::array skip_cases = { 0u, 1u, 100u };
    const std::array limit_cases = { 1u, 2u, 10u };

    for_subtests( combinations( skip_cases, limit_cases ),
        [ & ]( u64 skip, u64 limit )
    {
        TraceFixture f;
        f.enable( limit );
        f.config.trace.skip_events = skip;
        Program program( f.program );
        QueryFailureFixture q;
        trace::Recorder recorder( f.config.trace, program, "dfs" );
        q.queries.observe( &recorder );
        SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).value() );
        SYMSALA_CHECK( !q.queries.may_be_true( q.ctx.FALSE ).value() );
        SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).value() );
        q.queries.observe( nullptr );
        recorder.finish( "exhausted", q._stats );

        const auto records = f.records();
        u64 last_time = 0;
        u64 last_query_time = 0;
        for ( u64 i = 1; i < records.size(); ++i )
        {
            const auto &progress = records[ i ].at( "progress" ).as_object();
            const auto elapsed = std::stoull( progress.at( "elapsed_ns" ).as_string().c_str() );
            const auto query_time = std::stoull( progress.at( "query_time_ns" ).as_string().c_str() );
            SYMSALA_CHECK( elapsed >= last_time );
            SYMSALA_CHECK( query_time >= last_query_time );
            last_time = elapsed;
            last_query_time = query_time;
        }
        const auto &progress = records.back().at( "progress" ).as_object();
        SYMSALA_CHECK_EQUAL( {
            .actual = progress.at( "queries_started" ).as_string(),
            .expected = "3",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = progress.at( "queries_completed" ).as_string(),
            .expected = "3",
        } );
        SYMSALA_CHECK( last_query_time > 0 );
        if constexpr ( Statistics::enabled )
            SYMSALA_CHECK_EQUAL( {
                .actual = last_query_time,
                .expected = q._stats.solver.time_ns,
            } );
        SYMSALA_CHECK( !recorder.error() );
    } );
}

SYMSALA_TEST( skip_configuration_is_bounded )
{
    trace::Config config{ .file = "unused.jsonl" };
    config.skip_events = 1000000000;
    config.validate();

    config.skip_events = 1000000001;
    SYMSALA_CHECK_THROWS_AS( exc::Error, config.validate() );
}

} // namespace sala::sym::test
