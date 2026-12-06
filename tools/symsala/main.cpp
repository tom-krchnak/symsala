#include "finite_trial.hpp"
#include "options.hpp"
#include "report.hpp"

#include "sala/streaming.hpp"

#include "analysis/property.hpp"
#include "core/types.hpp"
#include "exec/exec.hpp"

#include <fstream>
#include <iostream>


namespace
{

using namespace sala::sym;

Program parse_program( const std::string &input )
{
    std::ifstream in( input );
    if ( !in )
        throw ERROR( "cannot open program: ", input );

    sala::Program program;
    in >> program;

    return Program( std::move( program ) );
}

bool run( const Options &opts )
{
    Program program = parse_program( opts.input );

    ExecConfig config;
    config.layout.ptr_bits = program.num_cpu_bits();
    if ( opts.search == "bfs" )
        config.search.strategy = search::Strategy::BFS;
    else if ( opts.search == "astar" )
        config.search.strategy = search::Strategy::AStar;
    else if ( opts.search == "progress-astar" )
        config.search.strategy = search::Strategy::ProgressAStar;
    else if ( opts.search == "astar2" )
        config.search.strategy = search::Strategy::AStar2;

    if ( !opts.alloc_failure.empty() )
    {
        config.alloc_failure = opts.alloc_failure == "may-fail"
            ? AllocFail::MayFail : AllocFail::Never;
    }

    if ( !opts.property.empty() )
        config.analysis = PropertyFile().load( opts.property );

    config.trace.file = opts.trace;
    config.trace.max_events = opts.trace_events;
    config.trace.skip_events = opts.trace_skip_events;
    config.trace.memory_bytes = opts.trace_memory_bytes;

    config.output.generate_tests = opts.generate_tests;
    config.output.source = opts.source;
    config.output.data_bits = opts.data_bits;

    if ( !opts.output_dir.empty() )
        config.output.directory = opts.output_dir;

    if ( opts.verbose )
    {
        config.output.on_create = []( const auto &path )
        {
            std::cout << "Output directory: " << path.string() << std::endl;
        };
    }

    const bool covered_by_finite_input = opts.finite_input
        && try_finite_input( program, config, opts.verbose );
    if ( covered_by_finite_input )
        return true;

    exec::Executor executor( std::move( program ), config );

    try
    {
        executor.run();
    }
    catch ( const exc::Error & )
    {
        if ( const auto *error = executor.trace_error() )
            std::cerr << "warning: incomplete diagnostic trace: " << error << '\n';

        if ( executor.analysis().has_result() )
            report_result( std::cout, std::cerr, executor, opts.verbose );

        throw;
    }

    if ( const auto *error = executor.trace_error() )
        std::cerr << "warning: incomplete diagnostic trace: " << error << '\n';

    return report_result( std::cout, std::cerr, executor, opts.verbose );
}

} // namespace


int main( int argc, char **argv )
{
    try
    {
        Options opts = parse_options( argc, argv );
        if ( opts.help )
        {
            std::cout << usage();
            return 0;
        }

        return run( opts ) ? 0 : 1;
    }
    catch ( std::exception &e )
    {
        std::cerr << "Error: " << e.what() << "\n";
    }
    catch ( ... )
    {
        std::cerr << "Unknown error\n";
    }

    return 1;
}
