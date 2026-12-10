#pragma once

#include "search/search.hpp"

#include <deque>
#include <utility>


namespace sala::sym::search
{

struct BFS final : Searcher
{
    void start( exec::State &initial ) override
    {
        reset();
        _pending.push_back( &initial );
    }

    exec::State &take() override
    {
        ASSERT( !empty(), "no state to take" );
        auto *state = _pending.front();
        _pending.pop_front();
        return *state;
    }

    void update( const exec::State &, view< exec::State * > successors ) override
    {
        adopt_pending( successors );
    }

    template< typename States >
    void adopt_pending( const States &states )
    {
        for ( auto *state : states )
        {
            ASSERT( state != nullptr, "cannot enqueue a null state" );
            _pending.push_back( state );
        }
    }

    void reset() { _pending.clear(); }
    auto drain_pending() { return std::exchange( _pending, {} ); }

    bool empty() const override { return _pending.empty(); }
    u64 size() const override { return _pending.size(); }

private:

    std::deque< exec::State * > _pending;
};

} // namespace sala::sym::search
