#pragma once

#include "search/search.hpp"
#include "utils/iter.hpp"

#include <utility>
#include <vector>


namespace sala::sym::search
{


struct DFS : Searcher
{
    void start( exec::State &initial ) override
    {
        reset();
        _states.push_back( initial.id );
    }

    u64 size() const override { return _states.size(); }

    opt< u32 > take() override
    {
        if ( empty() )
            return {};

        const auto id = _states.back();

        _states.pop_back();
        return id;
    }

    bool empty() const override { return _states.empty(); }

    void update( const exec::State &, view< exec::State * > ordered ) override
    {
        adopt_pending( util::reversed( ordered ) );
    }

    template< typename States >
    void adopt_pending( const States &states )
    {
        for ( auto *state : states )
        {
            ASSERT( state != nullptr, "cannot enqueue a null state" );
            _states.push_back( state->id );
        }
    }

    void reset() { _states.clear(); }
    auto drain_pending() { return std::exchange( _states, {} ); }

private:

    std::vector< u32 > _states;
};

} // namespace sala::sym
