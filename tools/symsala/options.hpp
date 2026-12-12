#pragma once

#include "core/error.hpp"
#include "search/types.hpp"

#include <charconv>
#include <cstdint>
#include <string>


inline const char *usage()
{
    return "usage: symsala [options] program.json\n"
        "       symsala --help\n"
        "\n"
        "Options:\n"
        "  --property file.prp  Analyze the specified property file\n"
        "  --output-dir path    Output base (default: symsala-output; existing names get -N)\n"
        "  --generate-tests     Publish concrete error-call tests immediately\n"
        "  --source file.c      Original C source for generated test metadata\n"
        "  --data-model model   LP64 or ILP32 (required with --generate-tests)\n"
        "  --search strategy    dfs (default), bfs, astar, astar2,\n"
        "                       scout:dfs,astar, or scout:greedy,astar\n"
        "                       A* modes require an error-call property; astar is always plain A*\n"
        "                       Scouts run first for 75s or 2000000 selections, then hand off to A*\n"
        "  --finite-input       Try bounded finite-input search before execution (Linux; opt-in)\n"
        "  --fold-branches      Fold eligible branch regions during execution (opt-in)\n"
        "  --testcomp           Enable --finite-input and --fold-branches\n"
        "  --allocation-failure policy  never (default) or may-fail; may-fail cannot generate tests\n"
        "  --trace file         Write an exclusive-create bounded diagnostic JSONL trace\n"
        "  --trace-events N     Payload event limit, 1..1000000 (default: 10000)\n"
        "  --trace-skip-events N  Skip 0..1000000000 payload events before capture (default: 0)\n"
        "  --trace-memory-bytes N  Raw page-backed frame bytes per snapshot, 0..256 (default: 0)\n"
        "  --verbose            Print execution details and enabled statistics\n"
        "  --help               Show this help and exit\n";
}

struct Options
{
    std::string input;
    std::string property;
    std::string output_dir;
    std::string source;
    std::string alloc_failure;
    std::string search;
    std::string trace;
    std::uint64_t trace_events = 10000;
    std::uint64_t trace_skip_events = 0;
    unsigned trace_memory_bytes = 0;

    unsigned data_bits = 0;

    bool generate_tests = false;
    bool finite_input = false;
    bool fold_branches = false;
    bool verbose = false;
    bool help = false;
};

inline Options parse_options( int argc, char **argv )
{
    Options opts;
    bool trace_events_seen = false;
    bool trace_skip_seen = false;
    bool trace_memory_seen = false;

    for ( int i = 1; i < argc; ++i )
    {
        const std::string arg = argv[ i ];

        auto value = [ & ]( std::string &v )
        {
            if ( !v.empty() )
                throw ERROR( arg, ": duplicate value" );

            const bool has_value = i + 1 != argc
                && !std::string( argv[ i + 1 ] ).starts_with( '-' );

            if ( !has_value )
                throw ERROR( arg, ": missing value" );

            v = argv[ ++i ];
        };

        const auto count = [ & ]( std::uint64_t low, std::uint64_t high )
        {
            std::string text;
            value( text );

            std::uint64_t parsed = 0;
            const auto last = text.data() + text.size();
            const auto result = std::from_chars( text.data(), last, parsed );
            if ( result.ec != std::errc{} || result.ptr != text.data() + text.size()
                    || parsed < low || parsed > high )
                throw ERROR( arg, ": invalid bounded count" );

            return parsed;
        };

        if ( arg == "--property" )
            value( opts.property );
        else if ( arg == "--output-dir" )
            value( opts.output_dir );
        else if ( arg == "--source" )
            value( opts.source );
        else if ( arg == "--data-model" )
        {
            if ( opts.data_bits )
                throw ERROR( "duplicate --data-model" );

            std::string model;
            value( model );
            if ( model != "LP64" && model != "ILP32" )
                throw ERROR( "--data-model expects LP64 or ILP32" );

            opts.data_bits = model == "LP64" ? 64 : 32;
        }
        else if ( arg == "--search" )
        {
            value( opts.search );
            (void) sala::sym::search::parse_strategy( opts.search );
        }
        else if ( arg == "--allocation-failure" )
        {
            value( opts.alloc_failure );
            if ( opts.alloc_failure != "never" && opts.alloc_failure != "may-fail" )
                throw ERROR( "--allocation-failure expects never or may-fail" );
        }
        else if ( arg == "--trace" )
            value( opts.trace );
        else if ( arg == "--trace-events" )
        {
            if ( trace_events_seen )
                throw ERROR( "duplicate --trace-events" );

            trace_events_seen = true;
            opts.trace_events = count( 1, 1000000 );
        }
        else if ( arg == "--trace-skip-events" )
        {
            if ( trace_skip_seen )
                throw ERROR( "duplicate --trace-skip-events" );

            trace_skip_seen = true;
            opts.trace_skip_events = count( 0, 1000000000 );
        }
        else if ( arg == "--trace-memory-bytes" )
        {
            if ( trace_memory_seen )
                throw ERROR( "duplicate --trace-memory-bytes" );

            trace_memory_seen = true;
            opts.trace_memory_bytes = count( 0, 256 );
        }
        else if ( arg == "--generate-tests" )
            opts.generate_tests = true;
        else if ( arg == "--finite-input" )
            opts.finite_input = true;
        else if ( arg == "--fold-branches" )
            opts.fold_branches = true;
        else if ( arg == "--testcomp" )
        {
            opts.finite_input = true;
            opts.fold_branches = true;
        }
        else if ( arg == "--verbose" )
            opts.verbose = true;
        else if ( arg == "--help" )
            opts.help = true;
        else if ( arg.starts_with( '-' ) || !opts.input.empty() )
            throw ERROR( usage() );
        else
            opts.input = arg;
    }

    if ( !opts.help )
    {
        if ( opts.input.empty() )
            throw ERROR( usage() );
        if ( opts.trace.empty() && ( trace_events_seen || trace_skip_seen || trace_memory_seen ) )
            throw ERROR( "trace capture controls require --trace" );

        if ( opts.generate_tests && ( opts.property.empty() || opts.source.empty() || !opts.data_bits ) )
            throw ERROR( "--generate-tests requires --property, --source, and --data-model" );

        if ( !opts.generate_tests && ( !opts.source.empty() || opts.data_bits ) )
            throw ERROR( "--source and --data-model require --generate-tests" );
    }

    return opts;
}
