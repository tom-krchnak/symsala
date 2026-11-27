#include "framework.hpp"
#include "fixture/cli.hpp"
#include "exec/fixture/executor.hpp"
#include "report.hpp"

#include <sstream>


namespace sala::sym::test
{

SYMSALA_TEST( cli_output )
{
    subtest( "options_accept_property_and_verbose", []
    {
        const auto parsed = options( { "program.json", "--property", "coverage.prp" } );
        SYMSALA_CHECK_EQUAL( parsed.input, "program.json" );
        SYMSALA_CHECK_EQUAL( parsed.property, "coverage.prp" );
        SYMSALA_CHECK( !parsed.verbose );
        SYMSALA_CHECK( !parsed.help );
        SYMSALA_CHECK( options( { "--verbose", "program.json" } ).verbose );
        SYMSALA_CHECK( options( { "program.json", "--verbose" } ).verbose );
    } );

    subtest( "search_strategy_options", []
    {
        SYMSALA_CHECK( options( { "program.json" } ).search.empty() );
        for ( const auto strategy : { "dfs", "astar" } )
            SYMSALA_CHECK_EQUAL( options( { "--search", strategy, "program.json" } ).search, strategy );
        SYMSALA_CHECK_THROWS_AS( options( { "program.json", "--search" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--search", "invalid", "program.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--search", "dfs", "--search", "astar", "program.json" } ), exc::Error );
    } );

    subtest( "allocation_failure_policy_options", []
    {
        SYMSALA_CHECK( options( { "program.json" } ).alloc_failure.empty() );
        for ( const auto policy : { "never", "may-fail" } )
            SYMSALA_CHECK_EQUAL( options( { "--allocation-failure", policy,
                "program.json" } ).alloc_failure, policy );
        SYMSALA_CHECK_THROWS_AS( options( { "program.json", "--allocation-failure" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--allocation-failure", "invalid", "program.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--allocation-failure", "never",
            "--allocation-failure", "may-fail", "program.json" } ), exc::Error );
    } );

    subtest( "generation_options_are_explicit_and_checked", []
    {
        const auto parsed = options( { "--generate-tests", "--source", "task.c",
            "--property", "goal.prp", "--data-model", "LP64", "--output-dir", "out/run", "task.json" } );
        SYMSALA_CHECK( parsed.generate_tests );
        SYMSALA_CHECK_EQUAL( parsed.data_bits, 64u );
        SYMSALA_CHECK_EQUAL( parsed.source, "task.c" );
        SYMSALA_CHECK_EQUAL( parsed.output_dir, "out/run" );
        SYMSALA_CHECK_THROWS_AS( options( { "--generate-tests", "task.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--source", "task.c", "task.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--data-model", "LLP64", "task.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--output-dir", "a", "--output-dir", "b", "task.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--source", "--help", "task.json" } ), exc::Error );
    } );

    subtest( "help_does_not_require_an_input_file", []
    {
        const auto help = options( { "--help" } );
        SYMSALA_CHECK( help.help );
        SYMSALA_CHECK( help.input.empty() );
        SYMSALA_CHECK( options( { "--verbose", "--help" } ).help );
        SYMSALA_CHECK( options( { "missing.json", "--help" } ).help );

        const std::string text = usage();
        SYMSALA_CHECK( text.starts_with( "usage: symsala " ) );
        SYMSALA_CHECK( text.find( "--help" ) != std::string::npos );
        SYMSALA_CHECK( text.find( "--property file.prp" ) != std::string::npos );
        SYMSALA_CHECK( text.find( "--verbose" ) != std::string::npos );
        SYMSALA_CHECK( text.find( "--format" ) == std::string::npos );
        SYMSALA_CHECK_THROWS_AS( options( { "--help", "--invalid" } ), exc::Error );
    } );

    subtest( "reject_removed_formats_and_invalid_options", []
    {
        SYMSALA_CHECK_THROWS_AS( options( { "program.json", "--format", "json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--format", "human", "program.json" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "program.json", "--property" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "--verbose" } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( {} ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( options( { "first.json", "second.json" } ), exc::Error );
    } );

    subtest( "covered_goal_has_concise_and_verbose_reports", []
    {
        ExecutorFixture f;
        const auto main = f.function();
        const auto target = f.function( "reach_error" );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
        f.run();
        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "changed_after_run" };
        std::ostringstream verbose, errors, concise;

        SYMSALA_CHECK( report_result( concise, errors, *f.executor ) );
        SYMSALA_CHECK_EQUAL( concise.str(), "COVERED(error-call)\n" );
        SYMSALA_CHECK( report_result( verbose, errors, *f.executor, true ) );
        SYMSALA_CHECK( verbose.str().find( "Property: error-call coverage\nTarget: reach_error\n"
            "Test generated: no\n" ) != std::string::npos );
        SYMSALA_CHECK( verbose.str().find( "Hit (state 0):\n  function 1\n  block 0\n"
            "  instruction 0\n" ) != std::string::npos );
        SYMSALA_CHECK( verbose.str().find( "Coverage:" ) == std::string::npos );
        SYMSALA_CHECK( verbose.str().find( "Exploration:" ) == std::string::npos );
        SYMSALA_CHECK_EQUAL( verbose.str().find( "Statistics:\n" ) != std::string::npos,
            Statistics::enabled );

        if constexpr ( Statistics::enabled )
        {
            SYMSALA_CHECK( verbose.str().find( "  exec:\n    states: 1\n" ) != std::string::npos );
            SYMSALA_CHECK( verbose.str().find( "  eval:\n    instructions: 2\n" ) != std::string::npos );
            SYMSALA_CHECK( verbose.str().find( "  solver:\n    queries: 1\n    sat: 1\n" )
                != std::string::npos );
        }

        SYMSALA_CHECK( errors.str().empty() );

        const auto &stats = f.executor->statistics();
        const u64 expected = Statistics::enabled ? 1 : 0;
        SYMSALA_CHECK_EQUAL( stats.eval.instructions, 2 * expected );
        SYMSALA_CHECK_EQUAL( stats.solver.queries, expected );
        SYMSALA_CHECK_EQUAL( stats.solver.sat, expected );
        SYMSALA_CHECK_EQUAL( stats.exec.max_pending_states, expected );

        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Covered );
        SYMSALA_CHECK_EQUAL( stats.eval.instructions, 2 * expected );
        SYMSALA_CHECK_EQUAL( stats.solver.queries, expected );
    } );

    subtest( "uncovered_and_incomplete_are_distinguished", []
    {
        for ( const auto incomplete : { false, true } )
        {
            ExecutorFixture f;
            const auto main = f.function();
            f.emit( main, 0, incomplete ? Opcode::__INVALID__ : Opcode::RET );
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
            f.run();
            std::ostringstream out, errors, concise;

            SYMSALA_CHECK( report_result( concise, errors, *f.executor ) );
            SYMSALA_CHECK_EQUAL( concise.str(), incomplete ? "UNKNOWN(error-call)\n"
                : "NOT_COVERED(error-call)\n" );
            SYMSALA_CHECK( report_result( out, errors, *f.executor, true ) );
            SYMSALA_CHECK( out.str().starts_with( concise.str() ) );
            SYMSALA_CHECK( out.str().find( "Target: reach_error\n" ) != std::string::npos );
            SYMSALA_CHECK( out.str().find( "Hit (state" ) == std::string::npos );
            SYMSALA_CHECK( out.str().find( "Coverage:" ) == std::string::npos );
            SYMSALA_CHECK( out.str().find( "Exploration:" ) == std::string::npos );
            SYMSALA_CHECK_EQUAL( errors.str().empty(), !incomplete );
        }
    } );

    subtest( "ordinary_execution_preserves_exit_policy", []
    {
        for ( const auto opcode : { Opcode::RET, Opcode::HALT, Opcode::__INVALID__ } )
        {
            ExecutorFixture f;
            const auto main = f.function();
            f.emit( main, 0, opcode );
            f.run();
            std::ostringstream out, errors;

            SYMSALA_CHECK_EQUAL( report_result( out, errors, *f.executor ),
                opcode == Opcode::RET );
            SYMSALA_CHECK_EQUAL( out.str(), opcode == Opcode::RET ? "Execution: completed\n"
                : opcode == Opcode::HALT ? "Execution: failed\n" : "Execution: incomplete\n" );
            SYMSALA_CHECK_EQUAL( errors.str().empty(), opcode == Opcode::RET );
        }
    } );
}

} // namespace sala::sym::test
