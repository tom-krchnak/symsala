#pragma once

#include "core/error.hpp"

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
        "  --search strategy    dfs (default) or astar (requires an error-call property)\n"
        "  --allocation-failure policy  never (default) or may-fail; may-fail cannot generate tests\n"
        "  --infer-complementary-branch  Skip the second check after a certified UNSAT arm\n"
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

    unsigned data_bits = 0;

    bool generate_tests = false;
    bool infer_complementary_branch = false;
    bool verbose = false;
    bool help = false;
};

inline Options parse_options( int argc, char **argv )
{
    Options opts;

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
            if ( opts.search != "dfs" && opts.search != "astar" )
                throw ERROR( "--search expects dfs or astar" );
        }
        else if ( arg == "--allocation-failure" )
        {
            value( opts.alloc_failure );
            if ( opts.alloc_failure != "never" && opts.alloc_failure != "may-fail" )
                throw ERROR( "--allocation-failure expects never or may-fail" );
        }
        else if ( arg == "--generate-tests" )
            opts.generate_tests = true;
        else if ( arg == "--infer-complementary-branch" )
            opts.infer_complementary_branch = true;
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

        if ( opts.generate_tests && ( opts.property.empty() || opts.source.empty() || !opts.data_bits ) )
            throw ERROR( "--generate-tests requires --property, --source, and --data-model" );

        if ( !opts.generate_tests && ( !opts.source.empty() || opts.data_bits ) )
            throw ERROR( "--source and --data-model require --generate-tests" );
    }

    return opts;
}
