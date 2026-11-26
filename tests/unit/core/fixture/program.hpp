#pragma once

#include "core/program.hpp"


namespace sala::sym::test
{

struct ProgramFixture
{
    ProgramFixture()
    {
        function( sala::Program::static_initializer_name() );
    }

    u32 function( const std::string &name = "main" )
    {
        const auto index = static_cast< u32 >( program.functions().size() );
        program.push_back_function( name ).push_back_basic_block();
        return index;
    }

    sala::Program program;
};

} // namespace sala::sym::test
