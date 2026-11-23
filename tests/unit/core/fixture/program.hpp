#pragma once

#include "core/program.hpp"


namespace sala::sym::test
{

struct ProgramFixture
{
    u32 function( const std::string &name = "main" )
    {
        const auto index = static_cast< u32 >( program.functions().size() );
        program.push_back_function( name ).push_back_basic_block();
        return index;
    }

    Program program;
    ProgramView view{ program };
};

} // namespace sala::sym::test
