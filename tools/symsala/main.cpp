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
    if ( !opts.property.empty() )
        config.analysis = PropertyFile().load( opts.property );

    exec::Executor executor( std::move( program ), config );
    executor.run();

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
