#pragma once

#include "search/target_distances.hpp"
#include "search/search.hpp"

#include <algorithm>
#include <queue>
#include <tuple>


namespace sala::sym::search
{

struct AStar : Searcher
{
    AStar( const Program &program, std::string_view target )
        : _distances( program, target )
    {}

    TargetDistances::Distance distance( const exec::State &state ) const;

    void start( exec::State &initial ) override
    {
        _pending = {};
        _ticket = 0;
        publish( &initial );
    }

    opt< u32 > take() override
    {
        if ( empty() )
            return {};

        const auto id = _pending.top().id;
        _pending.pop();

        return id;
    }

    void update( const exec::State &, view< exec::State * > successors ) override
    {
        adopt_pending( successors );
    }

    template< typename States >
    void adopt_pending( const States &states )
    {
        for ( auto *state : states )
            publish( state );
    }

    bool empty() const override
    {
        return _pending.empty();
    }

    u64 size() const override
    {
        return _pending.size();
    }

protected:

    bool _progress = false;

    void finish_progress()
    {
        _pending.restore_astar_scores();
        _progress = false;
    }

private:

    struct Pending
    {
        u32 id;
        u64 depth;

        TargetDistances::Distance score;
        TargetDistances::Distance distance;

        u64 ticket;
    };

    struct Later
    {
        bool operator()( const Pending &a, const Pending &b ) const
        {
            return std::tie( a.score, a.distance, a.ticket )
                > std::tie( b.score, b.distance, b.ticket );
        }
    };

    struct Frontier : std::priority_queue< Pending, std::vector< Pending >, Later >
    {
        void restore_astar_scores()
        {
            // Pending states do not execute or change depth while enqueued.
            for ( auto &entry : c )
                entry.score = TargetDistances::add( entry.depth, entry.distance );

            std::make_heap( c.begin(), c.end(), comp );
        }
    };

    void publish( const exec::State *state )
    {
        ASSERT( state != nullptr, "cannot enqueue a null state" );
        ASSERT( _ticket != TargetDistances::infinity, "search ticket IDs exhausted" );

        const auto remaining = distance( *state );
        const auto score = _progress ? remaining : TargetDistances::add( state->depth, remaining );

        _pending.push( { state->id, state->depth, score, remaining, _ticket++ } );
    }

    TargetDistances _distances;

    Frontier _pending;
    u64 _ticket = 0;
};

} // namespace sala::sym::search
