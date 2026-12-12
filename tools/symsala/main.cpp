#include "options.hpp"
#include "run.hpp"

#include "sala/streaming.hpp"

#include "analysis/property.hpp"
#include "core/program.hpp"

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
    config.finite_input = opts.finite_input;
    config.fold_branches = opts.fold_branches;
    if ( !opts.search.empty() )
        config.search.strategy = search::parse_strategy( opts.search );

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

    return run_program( std::move( program ), config,
        std::cout, std::cerr, opts.verbose );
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
