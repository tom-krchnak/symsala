#pragma once

#include "fixture/program_builder.hpp"
#include "exec/state.hpp"
#include "search/search.hpp"

#include <chrono>


namespace sala::sym::test
{

struct DispatchClock
{
    using time_point = std::chrono::steady_clock::time_point;
    static inline time_point time{};
    static time_point now() { return time; }
};

struct SearchFixture : ProgramBuilder
{
    exec::State pending( u32 id,
        std::initializer_list< ProgramLocation > locations )
    {
        exec::State state( id, mem::State{} );

        for ( const auto loc : locations )
        {
            exec::Frame frame{ .loc = loc, .scope = state.new_scope() };
            state.frames.push_back( std::move( frame ) );
        }

        return state;
    }
};

} // namespace sala::sym::test
