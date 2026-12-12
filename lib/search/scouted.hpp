#pragma once

#include "search/search.hpp"

#include <chrono>
#include <utility>


namespace sala::sym::search
{

// One scout window from the start of each run, followed by the primary policy.
// Handoff preserves pending publication order and resolves IDs through the live
// state manager; queues must not retain pointers to reclaimable state objects.
template< typename Primary, typename Scout, u32 TimeLimitSeconds = 75,
    u64 SelectionLimit = 2'000'000, typename Clock = std::chrono::steady_clock >
struct Scouted final : Searcher
{
    Scouted( const exec::StateManager &states, Primary primary, Scout scout )
        : _states( states )
        , _primary( std::move( primary ) )
        , _scout( std::move( scout ) )
    {}

    void start( exec::State &initial ) override
    {
        _scouting = true;
        _remaining = SelectionLimit;
        _deadline = Clock::now() + std::chrono::seconds( TimeLimitSeconds );
        _primary.reset();
        _scout.start( initial );
    }

    void update( const exec::State &parent, view< exec::State * > successors ) override
    {
        if ( _scouting )
            _scout.update( parent, successors );
        else
            _primary.update( parent, successors );
    }

    opt< u32 > take() override
    {
        if ( _scouting )
        {
            const bool can_scout = !_scout.empty()
                && _remaining && Clock::now() < _deadline;
            if ( can_scout )
            {
                --_remaining;
                return _scout.take();
            }

            for ( const auto id : _scout.drain_pending() )
            {
                const auto *state = _states.find( id );
                if ( !state || state->status() != exec::State::Status::Running )
                    continue;

                const exec::State *pending[] = { state };
                _primary.adopt_pending( pending );
            }

            _scouting = false;
        }

        return _primary.take();
    }

    bool empty() const override { return _primary.empty() && _scout.empty(); }
    u64 size() const override { return _primary.size() + _scout.size(); }

private:

    const exec::StateManager &_states;
    Primary _primary;
    Scout _scout;

    bool _scouting = false;
    u64 _remaining = SelectionLimit;
    typename Clock::time_point _deadline{};
};

} // namespace sala::sym::search
