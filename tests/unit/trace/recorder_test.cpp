#include "framework.hpp"
#include "fixture/trace.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( trace_is_off_by_default )
{
    TraceFixture f;
    auto executor = f.plain_executor();
    SYMSALA_CHECK( !f.config.trace.enabled() );
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.run(),
        .expected = exec::RunResult::Exhausted,
    } );
    SYMSALA_CHECK( !executor.trace_error() );
    SYMSALA_CHECK( std::filesystem::is_empty( f.files.path ) );
}

SYMSALA_TEST( trace_preserves_execution_and_terminal_release )
{
    for ( const auto bits : { 32u, 64u } )
    {
        TraceFixture baseline( bits );
        TraceFixture traced( bits );
        traced.enable( 10000, 64 );
        auto off = baseline.plain_executor();
        auto on = traced.plain_executor();
        SYMSALA_CHECK_EQUAL( {
            .actual = off.run(),
            .expected = on.run(),
        } );
        SYMSALA_CHECK( !on.trace_error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = off.num_states(),
            .expected = on.num_states(),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = off.num_live_states(),
            .expected = 0
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = on.num_live_states(),
            .expected = 0
        } );

        for ( const auto status : { exec::State::Status::Completed,
            exec::State::Status::Error, exec::State::Status::Incomplete } )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = off.summary().count( status ),
                .expected = on.summary().count( status ),
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = off.summary().terminals.size(),
            .expected = on.summary().terminals.size()
        } );

        if constexpr ( Statistics::enabled )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = off.statistics().eval.instructions,
                .expected = on.statistics().eval.instructions,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = off.statistics().solver.queries,
                .expected = on.statistics().solver.queries,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = off.statistics().exec.forks,
                .expected = on.statistics().exec.forks,
            } );
        }
        const auto records = traced.records();
        SYMSALA_CHECK( trace_type( records.front(), "run_begin" ) );
        SYMSALA_CHECK( trace_type( records.back(), "run_end" ) );
        SYMSALA_CHECK( !records.back().at( "truncated" ).as_bool() );
        SYMSALA_CHECK_EQUAL( {
            .actual = trace_count( records, "state_created" ),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = trace_count( records, "fork" ),
            .expected = on.num_states() - 1,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = trace_count( records, "state_status" ),
            .expected = on.num_states(),
        } );
        SYMSALA_CHECK( trace_count( records, "select" ) > 0 );
        SYMSALA_CHECK( trace_count( records, "query_end" ) > 0 );
        SYMSALA_CHECK_EQUAL( {
            .actual = trace_count( records, "query_start" ),
            .expected = trace_count( records, "query_end" ),
        } );
        if constexpr ( Statistics::enabled )
            SYMSALA_CHECK_EQUAL( {
                .actual = trace_count( records, "query_end" ),
                .expected = on.statistics().solver.queries,
            } );

        bool concrete = false, symbolic = false, uninitialized = false;
        for ( const auto &record : records )
        {
            if ( trace_type( record, "state_status" ) )
            {
                auto storage = record.at( "memory" ).as_object().at( "storage" );
                SYMSALA_CHECK( storage.as_string() != "released" );
            }

            const auto *memory = record.if_contains( "memory" );
            if ( !memory )
                continue;

            const auto *variables = memory->as_object().if_contains( "variables" );
            if ( !variables )
                continue;

            u64 captured = 0;
            SYMSALA_CHECK( variables->as_array().size() <= 8 );
            for ( const auto &variable : variables->as_array() )
            {
                const auto *cells = variable.as_object().if_contains( "cells" );
                if ( !cells )
                    continue;

                captured += cells->as_array().size();
                for ( const auto &cell : cells->as_array() )
                {
                    concrete |= cell.is_int64() || cell.is_uint64();
                    symbolic |= cell.is_object();
                    uninitialized |= cell.is_null();
                }
            }

            SYMSALA_CHECK( captured <= 64 );
        }

        SYMSALA_CHECK( concrete && symbolic && uninitialized );
        struct stat info{};
        SYMSALA_CHECK_EQUAL( {
            .actual = ::stat( traced.config.trace.file.c_str(), &info ),
            .expected = 0,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = info.st_mode & 0077,
            .expected = 0u,
        } );
    }
}

SYMSALA_TEST( trace_terminal_snapshots_match_owned_diagnostics_after_state_reclamation )
{
    for ( const auto bits : { 32u, 64u } )
    {
        TraceFixture f( bits );
        f.fail_branches();
        f.enable( 10000, 64 );

        auto executor = f.plain_executor();
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.run(),
            .expected = exec::RunResult::Incomplete
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.num_live_states(),
            .expected = 0
        } );

        const auto &terminals = executor.summary().terminals;
        SYMSALA_CHECK( !terminals.empty() );

        u64 matched = 0;
        for ( const auto &record : f.records() )
        {
            if ( !trace_type( record, "state_status" )
                    || !record.if_contains( "reason" ) )
                continue;

            const auto id = std::stoul( std::string( record.at( "state" ).as_string() ) );
            const auto &terminal = terminals.at( static_cast< u32 >( id ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = record.at( "reason" ).as_string(),
                .expected = terminal.error.reason()
            } );
            SYMSALA_CHECK( terminal.location.has_value() );

            const auto &pc = record.at( "terminal_pc" ).as_object();
            SYMSALA_CHECK_EQUAL( {
                .actual = boost::json::value_to< u32 >( pc.at( "function" ) ),
                .expected = terminal.location->func
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = boost::json::value_to< u32 >( pc.at( "block" ) ),
                .expected = terminal.location->block
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = boost::json::value_to< u32 >( pc.at( "instruction" ) ),
                .expected = terminal.location->instr
            } );
            SYMSALA_CHECK( record.at( "memory" ).as_object().at( "storage" ).as_string()
                != "released" );

            ++matched;
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = matched,
            .expected = terminals.size()
        } );
    }
}

SYMSALA_TEST( trace_observers_reset_cleanly_between_runs )
{
    TraceFixture f;
    f.enable();
    const auto first = f.config.trace.file;
    auto executor = f.plain_executor();

    SYMSALA_CHECK_EQUAL( {
        .actual = executor.run(),
        .expected = exec::RunResult::Exhausted,
    } );
    const auto original = read_text( first );
    f.config.trace.file.clear();
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.run(),
        .expected = exec::RunResult::Exhausted,
    } );
    SYMSALA_CHECK( !executor.trace_error() );
    SYMSALA_CHECK_EQUAL( {
        .actual = read_text( first ),
        .expected = original,
    } );
    f.config.trace.file = f.files.path / "second.jsonl";
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.run(),
        .expected = exec::RunResult::Exhausted,
    } );
    const auto records = f.records();
    SYMSALA_CHECK( trace_type( records.front(), "run_begin" ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = trace_count( records, "state_created" ),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = trace_count( records, "fork" ),
        .expected = 1u,
    } );
    SYMSALA_CHECK( !executor.trace_error() );
}

SYMSALA_TEST( trace_records_dfs_and_astar_coverage_without_policy_changes )
{
    for ( const auto strategy : { search::Strategy::DFS, search::Strategy::AStar } )
    {
        TraceFixture f( 64, true );
        f.config.search.strategy = strategy;
        f.enable();
        auto executor = f.plain_executor();
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.run(),
            .expected = exec::RunResult::Covered,
        } );
        const auto records = f.records();
        SYMSALA_CHECK_EQUAL( {
            .actual = records.front().at( "search" ).as_string(),
            .expected = strategy == search::Strategy::DFS ? "dfs" : "astar",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = records.back().at( "result" ).as_string(),
            .expected = "covered",
        } );
        SYMSALA_CHECK( trace_count( records, "fork" ) > 0 );
    }
}

SYMSALA_TEST( trace_budget_keeps_footer_and_does_not_stop_execution )
{
    TraceFixture f;
    f.enable( 1, 256 );
    auto executor = f.plain_executor();
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.run(),
        .expected = exec::RunResult::Exhausted,
    } );
    SYMSALA_CHECK( !executor.trace_error() );
    const auto records = f.records();
    SYMSALA_CHECK_EQUAL( {
        .actual = records.size(),
        .expected = 3u,
    } );
    SYMSALA_CHECK( records.back().at( "truncated" ).as_bool() );
    SYMSALA_CHECK_EQUAL( {
        .actual = records.back().at( "events" ).as_string(),
        .expected = "1",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.num_states(),
        .expected = 2u,
    } );
}

SYMSALA_TEST( trace_never_overwrites_existing_files_or_symlinks )
{
    for ( const bool symlink : { false, true } )
    {
        TraceFixture f;
        f.enable();
        const auto existing = symlink
            ? f.files.path / "source.json"
            : f.config.trace.file;
        { std::ofstream out( existing ); out << "sentinel"; }
        if ( symlink )
            std::filesystem::create_symlink( existing, f.config.trace.file );

        auto executor = f.plain_executor();
        SYMSALA_CHECK_THROWS_AS( exc::Error, executor.run() );
        SYMSALA_CHECK_EQUAL( {
            .actual = read_text( existing ),
            .expected = "sentinel",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.num_states(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.analysis().result(),
            .expected = exec::RunResult::Incomplete,
        } );
    }
}

SYMSALA_TEST( execution_exception_finishes_and_detaches_trace )
{
    TraceFixture f( 64, true );
    f.enable();
    f.config.output.enabled = true;
    f.config.output.generate_tests = true;
    f.config.output.data_bits = 64;
    f.config.output.directory = f.files.path / "out";
    f.config.output.source = f.files.path / "missing.c";

    auto executor = f.plain_executor();
    SYMSALA_CHECK_THROWS_AS( exc::Error, executor.run() );
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.analysis().result(),
        .expected = exec::RunResult::Incomplete,
    } );
    SYMSALA_CHECK( !executor.trace_error() );
    const auto records = f.records();
    SYMSALA_CHECK( trace_type( records.back(), "run_end" ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = records.back().at( "result" ).as_string(),
        .expected = "failed",
    } );
    SYMSALA_CHECK( !records.back().at( "reason" ).as_string().empty() );
}

SYMSALA_TEST( trace_rejects_unbounded_or_invalid_configuration )
{
    TraceFixture f;
    f.enable();

    for ( const auto limit : { 0ull, 1000001ull } )
    {
        auto config = f.config.trace;
        config.max_events = limit;
        SYMSALA_CHECK_THROWS_AS( exc::Error, config.validate() );
    }

    auto config = f.config.trace;
    config.memory_bytes = 257;
    SYMSALA_CHECK_THROWS_AS( exc::Error, config.validate() );
    config = f.config.trace;
    config.file = std::string( "bad\0path", 8 );
    SYMSALA_CHECK_THROWS_AS( exc::Error, config.validate() );
    config.file.clear();
    SYMSALA_CHECK_THROWS_AS( exc::Error, config.validate() );
}

SYMSALA_TEST( trace_bounds_and_sanitizes_display_text )
{
    TraceFixture f;
    f.program.function_ref( 1 ).set_name( std::string( 255, 'a' ) + "\xc3\xa9\xff" );
    f.enable();
    auto executor = f.plain_executor();
    SYMSALA_CHECK_EQUAL( {
        .actual = executor.run(),
        .expected = exec::RunResult::Exhausted,
    } );
    SYMSALA_CHECK( !executor.trace_error() );
    bool found = false;

    for ( const auto &record : f.records() )
    {
        const auto *frames = record.if_contains( "frames" );
        if ( !frames )
            continue;

        for ( const auto &frame : frames->as_array() )
        {
            const auto &name = frame.as_object().at( "name" ).as_string();
            SYMSALA_CHECK( name.size() <= 256 );
            found |= name.size() == 255;
        }
    }
    SYMSALA_CHECK( found );
}

SYMSALA_TEST( query_trace_distinguishes_results_and_failures )
{
    TraceFixture f;
    f.enable();
    Program program( f.program );
    trace::Recorder recorder( f.config.trace, program, "dfs" );
    QueryFailureFixture q;
    q.queries.observe( &recorder );

    SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).value() );
    SYMSALA_CHECK( !q.queries.may_be_true( q.ctx.FALSE ).value() );

    const auto value = q.ctx.fresh( "value", q.ctx.bv_sort( 8 ) );
    SYMSALA_CHECK( q.queries.get_value( value ).has_value() );

    const std::vector< Expr > terms{ value }, impossible{ q.ctx.FALSE };
    SYMSALA_CHECK( q.queries.get_values( terms ).has_value() );
    SYMSALA_CHECK( !q.queries.get_value( value, impossible ).has_value() );

    q.faults.unknown = true;
    q.faults.reason = "injected unknown";
    SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).is_failure() );

    q.faults.reason = "timeout";
    SYMSALA_CHECK( q.queries.get_values( terms ).is_failure() );

    q.faults.unknown = false;
    q.faults.stage = QueryStage::Check;
    q.faults.kind = exec::QueryFailureKind::Unsupported;
    q.faults.reason = std::string( 600, 'x' );
    SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).is_failure() );

    q.faults.stage = QueryStage::Eval;
    q.faults.kind = exec::QueryFailureKind::Failure;
    SYMSALA_CHECK( q.queries.get_value( value ).is_failure() );

    q.queries.observe( nullptr );
    recorder.finish( "exhausted", q._stats );
    SYMSALA_CHECK( !recorder.error() );

    const auto records = f.records();
    std::vector< std::string > outcomes;
    for ( const auto &record : records )
    {
        if ( !trace_type( record, "query_end" ) )
            continue;

        outcomes.emplace_back( record.at( "outcome" ).as_string().c_str() );
        SYMSALA_CHECK( record.at( "reason" ).as_string().size() <= 256 );
        SYMSALA_CHECK( record.at( "dispatch_state" ).is_null() );
    }

    const std::vector< std::string > expected{ "true", "false", "values", "values",
        "unsatisfiable", "unknown", "timeout", "unsupported", "failure" };
    SYMSALA_CHECK_EQUAL( {
        .actual = outcomes,
        .expected = expected,
    } );
}

SYMSALA_TEST( array_diagnostics_do_not_evaluate_or_detach_memory )
{
    TraceFixture f;
    f.enable( 100, 256 );
    Program program( f.program );
    QueryFailureFixture q;
    auto data = make_ptr< mem::Data >( q.ctx, TargetLayout{} );
    data->storage.promote();

    exec::State state( 0, mem::State( std::move( data ) ) );
    const auto shared = state.mem;
    const auto &immutable = std::as_const( state.mem );
    const auto *before = &mem::memory_data( immutable );

    trace::Recorder recorder( f.config.trace, program, "dfs" );
    const auto simplifications = q.faults.simplifications;
    recorder.selected( state, 0 );
    recorder.finish( "exhausted", q._stats );

    SYMSALA_CHECK( !recorder.error() );
    SYMSALA_CHECK_EQUAL( {
        .actual = &mem::memory_data( immutable ),
        .expected = before,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = q.faults.checks,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = q.faults.models,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = q.faults.simplifications,
        .expected = simplifications,
    } );

    const auto records = f.records();
    SYMSALA_CHECK_EQUAL( {
        .actual = records[ 1 ].at( "memory" ).as_object().at( "storage" ).as_string(),
        .expected = "array",
    } );
    SYMSALA_CHECK( records[ 1 ].at( "memory" ).as_object().contains( "capture" ) );
}

SYMSALA_TEST( trace_write_failure_is_sticky_and_does_not_change_query_results )
{
    TraceFixture f;
    f.enable();
    Program program( f.program );
    QueryFailureFixture q;

    trace::Recorder recorder( f.config.trace, program, "dfs" );
    q.queries.observe( &recorder );
    {
        BlockFileWrites blocked;
        SYMSALA_CHECK( q.queries.may_be_true( q.ctx.TRUE ).value() );
        SYMSALA_CHECK( !q.queries.may_be_true( q.ctx.FALSE ).value() );
        SYMSALA_CHECK( recorder.error() );
        recorder.finish( "exhausted", q._stats );
    }

    q.queries.observe( nullptr );
    SYMSALA_CHECK( recorder.error() );

    const auto records = f.records();
    SYMSALA_CHECK_EQUAL( {
        .actual = records.size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK( trace_type( records.front(), "run_begin" ) );
}

} // namespace sala::sym::test
