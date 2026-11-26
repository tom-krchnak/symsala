#pragma once

#include "core/error.hpp"

#include <string>


inline const char *usage()
{
    return "usage: symsala [--property file.prp] [--verbose] program.json\n"
        "       symsala --help\n"
        "\n"
        "Options:\n"
        "  --property file.prp  Analyze the specified property file\n"
        "  --verbose            Print execution details and enabled statistics\n"
        "  --help               Show this help and exit\n";
}

struct Options
{
    std::string input;
    std::string property;

    bool verbose = false;
    bool help = false;
};

Options parse_options( int argc, char **argv )
{
    Options opts;
    for ( int i = 1; i < argc; ++i )
    {
        const std::string arg = argv[ i ];
        if ( arg == "--property" )
        {
            if ( !opts.property.empty() || i + 1 == argc )
                throw ERROR( "--property requires one property file" );

            opts.property = argv[ ++i ];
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

    if ( opts.input.empty() && !opts.help )
        throw ERROR( usage() );

    return opts;
}
