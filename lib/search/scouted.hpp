#pragma once

#include "search/search.hpp"

#include <chrono>
#include <utility>


namespace sala::sym::search
{

// One scout window per run. After reset(), the scout accepts updates from a
// primary-selected parent. drain_pending() empties the scout in publication
// order (not selection order); adopt_pending() adds to the primary's live queue.
template< typename Primary, typename Scout, u32 TimeLimitSeconds = 75,
    u64 SelectionLimit = 2'000'000, typename Clock = std::chrono::steady_clock >
struct Scouted final : Searcher
{
    using Trigger = bool ( * )( const Primary &, view< exec::State * > );

    Scouted( const exec::StateManager &states, Primary primary,
            Scout scout, Trigger trigger )
        : _states( states )
        , _primary( std::move( primary ) )
        , _scout( std::move( scout ) )
        , _trigger( trigger )
    {
        ASSERT( _trigger != nullptr, "scouting requires an activation predicate" );
    }

    void start( exec::State &initial ) override
    {
        _phase = Phase::Waiting;
        _remaining = SelectionLimit;
        _scout.reset();
        _primary.start( initial );
    }

    void update( const exec::State &parent, view< exec::State * > successors ) override
    {
        const bool activate = _phase == Phase::Waiting
            && _trigger( _primary, successors );
        if ( activate )
        {
            _phase = Phase::Scouting;
            _deadline = Clock::now() + std::chrono::seconds( TimeLimitSeconds );
        }

        if ( _phase == Phase::Scouting )
            _scout.update( parent, successors );
        else
            _primary.update( parent, successors );
    }

    opt< u32 > take() override
    {
        if ( _phase == Phase::Scouting )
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

            _phase = Phase::Finished;
        }

        return _primary.take();
    }

    bool empty() const override { return _primary.empty() && _scout.empty(); }
    u64 size() const override { return _primary.size() + _scout.size(); }

private:

    enum class Phase { Waiting, Scouting, Finished };

    const exec::StateManager &_states;
    Primary _primary;
    Scout _scout;
    Trigger _trigger;

    Phase _phase = Phase::Waiting;
    u64 _remaining = SelectionLimit;
    typename Clock::time_point _deadline{};
};

} // namespace sala::sym::search
