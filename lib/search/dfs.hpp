#pragma once

#include "search/search.hpp"
#include "utils/iter.hpp"


namespace sala::sym::search
{


struct DFS : Searcher
{
    void start( exec::State &initial ) override
    {
        publish( &initial );
    }

    u64 size() const override { return _states.size(); }

    exec::State &take() override
    {
        ASSERT( !empty(), "no state to take" );
        exec::State *state = _states.back();

        _states.pop_back();
        return *state;
    }

    bool empty() const override { return _states.empty(); }

    void update( const exec::State &, view< exec::State * > ordered ) override
    {
        for ( auto *succ : util::reversed( ordered ) )
            publish( succ );
    }

private:

    void publish( exec::State *state )
    {
        _states.push_back( state );
    }

    std::vector< exec::State * > _states;
};

} // namespace sala::sym
