#pragma once

#include "search/search.hpp"
#include "search/target_distances.hpp"

#include <queue>
#include <tuple>
#include <unordered_map>


namespace sala::sym::search
{

struct AStar2 final : Searcher
{
    AStar2( const Program &program, std::string_view target );

    void start( exec::State &initial ) override;
    exec::State &take() override;
    void update( const exec::State &, view< exec::State * > successors ) override;

    bool empty() const override { return _pending.empty(); }
    u64 size() const override { return _pending.size(); }

private:

    struct Visit
    {
        u64 first_rank;
        u64 count;
    };
    using Counts = std::unordered_map< u64, Visit >;

    struct Pending
    {
        exec::State *state;
        double score;
        u64 ticket;

        ref< Counts > prefix;
        u64 observation;
        double penalty;
    };

    struct Later
    {
        bool operator()( const Pending &a, const Pending &b ) const
        {
            return std::tie( a.score, a.ticket ) > std::tie( b.score, b.ticket );
        }
    };

    u64 observation( const exec::State &state ) const;
    double next_penalty( u64 observation ) const;
    void publish( exec::State &state );

    TargetDistances _distances;
    std::vector< bool > _observable;
    std::priority_queue< Pending, std::vector< Pending >, Later > _pending;
    u64 _ticket = 0;

    ref< Counts > _active;
    double _active_penalty = 0;
};

} // namespace sala::sym::search
