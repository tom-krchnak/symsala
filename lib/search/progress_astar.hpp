#pragma once

#include "search/astar.hpp"

#include <chrono>


namespace sala::sym::search
{

template< typename Clock = std::chrono::steady_clock >
struct ProgressAStar : AStar
{
    using AStar::AStar;

    void start( exec::State &initial ) override
    {
        _deadline = Clock::now() + std::chrono::seconds( 90 );
        _progress = true;
        AStar::start( initial );
    }

    exec::State &take() override
    {
        const bool window_expired = _progress && Clock::now() >= _deadline;
        if ( window_expired )
            finish_progress();
        return AStar::take();
    }

private:
    typename Clock::time_point _deadline;
};

} // namespace sala::sym::search
