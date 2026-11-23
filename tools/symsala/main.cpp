#include "options.hpp"

#include "sala/streaming.hpp"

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

    sala::Program program;
    in >> program;

    return program;
}

bool run( const Options &opts )
{
    Program program = parse_program( opts.input );

    ExecConfig config;
    exec::Executor executor( program, config );
    const auto result = executor.run();
    bool success = result != exec::RunResult::Incomplete;

    for ( u64 i = 0; i < executor.num_states(); ++i )
    {
        const auto &terminal = executor.state( i ).terminal;
        if ( !terminal )
            continue;

        std::visit( []( const auto &error )
        {
            std::cerr << "Error: " << error.reason << '\n';
        }, terminal->error );

        success = false;
    }

    return success;
}

} // namespace


int main( int argc, char **argv )
{
    try
    {
        Options opts = parse_options( argc, argv );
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
