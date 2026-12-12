#pragma once

#include "search/target_distances.hpp"
#include "search/search.hpp"

#include <algorithm>
#include <queue>
#include <tuple>
#include <utility>
#include <vector>


namespace sala::sym::search
{

template< typename Policy >
struct BestFirst : Searcher
{
    using Distance = TargetDistances::Distance;

    BestFirst( const Program &program, std::string_view target )
        : _distances( program, target )
    {}

    Distance distance( const exec::State &state ) const
    {
        return _distances.stack_distance( state );
    }

    void start( exec::State &initial ) override
    {
        reset();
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

    bool empty() const override { return _pending.empty(); }
    u64 size() const override { return _pending.size(); }

    void reset()
    {
        _pending = {};
        _ticket = 0;
    }

    std::vector< u32 > drain_pending()
    {
        auto entries = _pending.drain_pending();
        std::sort( entries.begin(), entries.end(),
            []( const auto &a, const auto &b ) { return a.ticket < b.ticket; } );

        std::vector< u32 > ids;
        ids.reserve( entries.size() );
        for ( const auto &entry : entries )
            ids.push_back( entry.id );

        return ids;
    }

private:

    struct Pending
    {
        u32 id;
        Distance score;
        Distance distance;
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
        auto drain_pending() { return std::exchange( this->c, {} ); }
    };

    void publish( const exec::State *state )
    {
        ASSERT( state != nullptr, "cannot enqueue a null state" );
        ASSERT( _ticket != TargetDistances::infinity, "search ticket IDs exhausted" );

        const auto remaining = distance( *state );
        _pending.push( { state->id, Policy::score( state->depth, remaining ),
            remaining, _ticket++ } );
    }

    TargetDistances _distances;
    Frontier _pending;
    u64 _ticket = 0;
};

} // namespace sala::sym::search
