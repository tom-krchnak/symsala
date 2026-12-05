#pragma once

#include "exec/fixture/executor.hpp"

#include <chrono>


namespace sala::sym::test
{

struct DispatchClock
{
    using time_point = std::chrono::steady_clock::time_point;
    static inline time_point time{};
    static time_point now() { return time; }
};

struct SearchFixture : ExecutorFixture
{
    void successors( u32 function, u32 block,
        std::initializer_list< u32 > targets )
    {
        auto &function_ref = program.function_ref( function );
        auto &source = function_ref.basic_block_ref( block );

        for ( const auto target : targets )
            source.push_back_successor( target );
    }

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
