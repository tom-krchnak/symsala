#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/cli.hpp"
#include "fixture/state_reports.hpp"
#include "fixture/combinations.hpp"
#include "exec/fixture/executor.hpp"
#include "report.hpp"
#include "utils/string.hpp"

#include <sstream>

namespace sala::sym::test
{

SYMSALA_TEST( property_and_verbose_options )
{
    const auto parsed = options( { "program.json", "--property", "coverage.prp" } );

    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.input,
        .expected = "program.json",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.property,
        .expected = "coverage.prp",
    } );
    SYMSALA_CHECK( !parsed.verbose );
    SYMSALA_CHECK( !parsed.help );
    SYMSALA_CHECK( options( { "--verbose", "program.json" } ).verbose );
    SYMSALA_CHECK( options( { "program.json", "--verbose" } ).verbose );
}

SYMSALA_TEST( search_options )
{
    SYMSALA_CHECK( options( { "program.json" } ).search.empty() );
    for ( const auto strategy : { "dfs", "bfs", "astar", "progress-astar", "astar2" } )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = options( { "--search", strategy, "program.json" } ).search,
            .expected = strategy,
        } );
    }
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "program.json", "--search" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--search", "invalid", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--search", "dfs", "--search", "astar", "program.json" } ) );
}

SYMSALA_TEST( allocation_failure_options )
{
    SYMSALA_CHECK( options( { "program.json" } ).alloc_failure.empty() );
    for ( const auto policy : { "never", "may-fail" } )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = options( { "--allocation-failure", policy,
                "program.json" } ).alloc_failure,
            .expected = policy,
        } );
    }
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "program.json", "--allocation-failure" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--allocation-failure", "invalid", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--allocation-failure", "never",
            "--allocation-failure", "may-fail", "program.json" } ) );
}

SYMSALA_TEST( trace_options )
{
    SYMSALA_CHECK( options( { "program.json" } ).trace.empty() );

    const auto parsed = options( { "--trace", "run.jsonl", "--trace-events", "12",
        "--trace-memory-bytes", "64", "program.json" } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.trace,
        .expected = "run.jsonl",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.trace_events,
        .expected = 12u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.trace_memory_bytes,
        .expected = 64u,
    } );

    for ( const auto value : { "0", "1000001", "12x", "18446744073709551616" } )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            options( { "--trace", "run", "--trace-events", value, "program.json" } ) );
    }
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace-memory-bytes", "1", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace-events", "1", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace", "run", "--trace-memory-bytes", "257", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace", "run", "--trace-events", "2",
            "--trace-events", "2", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace", "run", "--trace-memory-bytes", "0",
            "--trace-memory-bytes", "0", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace", "a", "--trace", "b", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, options( { "program.json", "--trace" } ) );
}

SYMSALA_TEST( trace_skip_options )
{
    SYMSALA_CHECK_EQUAL( {
        .actual = options( { "program.json" } ).trace_skip_events,
        .expected = 0u,
    } );
    const auto parsed = options( { "--trace", "run.jsonl",
        "--trace-skip-events", "25000", "program.json" } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.trace_skip_events,
        .expected = 25000u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = options( { "--trace", "run", "--trace-skip-events", "0",
            "program.json" } ).trace_skip_events,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = options( { "--trace", "run", "--trace-skip-events",
            "1000000000", "program.json" } ).trace_skip_events,
        .expected = 1000000000u,
    } );
    for ( const auto value : { "1000000001", "12x", "18446744073709551616" } )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            options( { "--trace", "run", "--trace-skip-events",
                value, "program.json" } ) );
    }
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace-skip-events", "1", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--trace", "run", "--trace-skip-events", "0",
            "--trace-skip-events", "0", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "program.json", "--trace-skip-events" } ) );
}

SYMSALA_TEST( generation_options )
{
    const auto parsed = options( { "--generate-tests", "--source", "task.c",
        "--property", "goal.prp", "--data-model", "LP64",
        "--output-dir", "out/run", "task.json" } );

    SYMSALA_CHECK( parsed.generate_tests );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.data_bits,
        .expected = 64u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.source,
        .expected = "task.c",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = parsed.output_dir,
        .expected = "out/run",
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--generate-tests", "task.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--source", "task.c", "task.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--data-model", "LLP64", "task.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--output-dir", "a", "--output-dir", "b", "task.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--source", "--help", "task.json" } ) );
}

SYMSALA_TEST( help_without_input )
{
    const auto help = options( { "--help" } );

    SYMSALA_CHECK( help.help );
    SYMSALA_CHECK( help.input.empty() );
    SYMSALA_CHECK( options( { "--verbose", "--help" } ).help );
    SYMSALA_CHECK( options( { "missing.json", "--help" } ).help );

    const std::string text = usage();
    SYMSALA_CHECK( text.starts_with( "usage: symsala " ) );
    SYMSALA_CHECK( util::contains( text, "--help" ) );
    SYMSALA_CHECK( util::contains( text, "--property file.prp" ) );
    SYMSALA_CHECK( util::contains( text, "--verbose" ) );
    SYMSALA_CHECK( !util::contains( text, "--format" ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--help", "--invalid" } ) );
}

SYMSALA_TEST( invalid_options )
{
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "program.json", "--format", "json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--format", "human", "program.json" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "program.json", "--property" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "--verbose" } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( {} ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        options( { "first.json", "second.json" } ) );
}

SYMSALA_TEST( covered_reports )
{
    ExecutorFixture f;

    const auto main = f.function();
    const auto target = f.function( "reach_error" );
    f.emit( main, 0, Opcode::CALL, "f", { target } );
    f.cover_error_call();
    f.run();
    f.cover_error_call( "changed_after_run" );
    std::ostringstream verbose, errors, concise;

    SYMSALA_CHECK( report_result( concise, errors, *f.executor ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = concise.str(),
        .expected = "COVERED(error-call)\n",
    } );
    SYMSALA_CHECK( report_result( verbose, errors, *f.executor, true ) );
    SYMSALA_CHECK( util::contains( verbose.str(),
        "Property: error-call coverage\nTarget: reach_error\n"
        "Test generated: no\n" ) );
    SYMSALA_CHECK( util::contains( verbose.str(),
        "Hit (state 0):\n  function 1\n  block 0\n  instruction 0\n" ) );
    SYMSALA_CHECK( !util::contains( verbose.str(), "Coverage:" ) );
    SYMSALA_CHECK( !util::contains( verbose.str(), "Exploration:" ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = util::contains( verbose.str(), "Statistics:\n" ),
        .expected = Statistics::enabled,
    } );

    if constexpr ( Statistics::enabled )
    {
        SYMSALA_CHECK( util::contains( verbose.str(),
            "  exec:\n    states: 1\n" ) );
        SYMSALA_CHECK( util::contains( verbose.str(),
            "  eval:\n    instructions: 2\n" ) );
        SYMSALA_CHECK( util::contains( verbose.str(),
            "  solver:\n    queries: 1\n    sat: 1\n" ) );
    }

    SYMSALA_CHECK( errors.str().empty() );

    const auto &stats = f.executor->statistics();
    const u64 expected = statistics_count( 1 );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.eval.instructions,
        .expected = 2 * expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.solver.queries,
        .expected = expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.solver.sat,
        .expected = expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.exec.max_pending_states,
        .expected = expected,
    } );

    f.cover_error_call();

    const auto run_result = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result,
        .expected = exec::RunResult::Covered,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.eval.instructions,
        .expected = 2 * expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.solver.queries,
        .expected = expected,
    } );
}

SYMSALA_TEST( uncovered_and_incomplete_reports )
{
    for ( const auto incomplete : { false, true } )
    {
        ExecutorFixture f;

        const auto main = f.function();
        f.emit( main, 0, incomplete
            ? Opcode::__INVALID__
            : Opcode::RET );
        f.cover_error_call();
        f.run();
        std::ostringstream out, errors, concise;

        SYMSALA_CHECK( report_result( concise, errors, *f.executor ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = concise.str(),
            .expected = incomplete
                ? "UNKNOWN(error-call)\n"
                : "NOT_COVERED(error-call)\n",
        } );
        SYMSALA_CHECK( report_result( out, errors, *f.executor, true ) );
        SYMSALA_CHECK( out.str().starts_with( concise.str() ) );
        SYMSALA_CHECK( util::contains( out.str(), "Target: reach_error\n" ) );
        SYMSALA_CHECK( !util::contains( out.str(), "Hit (state" ) );
        SYMSALA_CHECK( !util::contains( out.str(), "Coverage:" ) );
        SYMSALA_CHECK( !util::contains( out.str(), "Exploration:" ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = errors.str().empty(),
            .expected = !incomplete,
        } );
    }
}

SYMSALA_TEST( execution_exit_policy )
{
    for ( const auto opcode : { Opcode::RET, Opcode::HALT, Opcode::__INVALID__ } )
    {
        ExecutorFixture f;

        const auto main = f.function();
        f.emit( main, 0, opcode );
        f.run();
        std::ostringstream out, errors;

        SYMSALA_CHECK_EQUAL( {
            .actual = report_result( out, errors, *f.executor ),
            .expected = opcode == Opcode::RET,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = out.str(),
            .expected = opcode == Opcode::RET
                ? "Execution: completed\n"
                : opcode == Opcode::HALT
                    ? "Execution: failed\n"
                    : "Execution: incomplete\n",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = errors.str().empty(),
            .expected = opcode == Opcode::RET,
        } );
    }
}

SYMSALA_TEST( reports_use_owned_diagnostics_in_id_order_after_reverse_order_reclamation )
{
    for_subtests( combinations( pointer_widths, std::array{ false, true } ),
        [ & ]( u32 bits, bool coverage )
    {
        StateReportsFixture f( bits );
        if ( coverage )
            f.cover_error_call();
        std::vector< u32 > released;
        exec::Executor executor( Program( f.program ), f.config,
            [ & ]( const exec::State &state ) { released.push_back( state.id ); } );

        SYMSALA_CHECK_EQUAL( {
            .actual = executor.run(),
            .expected = exec::RunResult::Incomplete
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.num_states(),
            .expected = 2
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.num_live_states(),
            .expected = 0
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = released,
            .expected = std::vector< u32 >( { 1, 0 } )
        } );

        const auto &terminals = executor.summary().terminals;
        SYMSALA_CHECK_EQUAL( {
            .actual = terminals.size(),
            .expected = 2
        } );
        SYMSALA_CHECK( terminals.at( 0 ).error.is_program_error() );
        SYMSALA_CHECK( terminals.at( 1 ).error.is_incomplete() );

        std::ostringstream out, errors;
        SYMSALA_CHECK_EQUAL( {
            .actual = report_result( out, errors, executor ),
            .expected = coverage
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = out.str(),
            .expected = coverage
                ? "UNKNOWN(error-call)\n"
                : "Execution: incomplete\n"
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = errors.str(),
            .expected = "Error: " + terminals.at( 0 ).error.reason()
                + "\nError: " + terminals.at( 1 ).error.reason() + "\n"
        } );
    } );
}

} // namespace sala::sym::test
