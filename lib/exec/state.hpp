#pragma once

#include "analysis/test_case.hpp"
#include "core/types.hpp"
#include "core/program.hpp"
#include "expr/expr.hpp"
#include "exec/path_cond.hpp"
#include "exec/summary.hpp"
#include "exec/frame_stack.hpp"
#include "exec/external/operation.hpp"
#include "core/statistics.hpp"
#include "utils/chunked.hpp"
#include <mem/memory.hpp>

#include <functional>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sala::sym::exec
{

struct MemoryInput
{
    Expr address;
    Expr extent;
    mem::State snapshot;
};

struct InputEvent
{
    opt< InputType > type;

    u32 width;
    Expr value;
    ProgramLocation location;
    bool replay_if_unobserved = false;

    std::string unsupported;
    ref< const MemoryInput > memory;

    bool is_opaque_result() const
    {
        return replay_if_unobserved && !type && width == 0
            && value.valid() && !unsupported.empty();
    }
};

struct GlobalBindings
{
    std::vector< Expr > constants;
    std::vector< Expr > statics;
};

struct State
{
    using Status = StateStatus;

    State( u32 id, mem::State mem )
        : id( id )
        , mem( std::move( mem ) )
    {}

    u32 id;
    u64 depth = 0;

    Status status() const
    {
        return _status;
    }

    opt< Terminal > terminal;

    PathCond path_cond;
    mem::State mem;

    ref< const GlobalBindings > global_bindings;
    FrameStack frames;

    util::Chunked< InputEvent > inputs;
    opt< ExternalOperation > external;


    const GlobalBindings &globals() const
    {
        static const GlobalBindings empty;
        return global_bindings ? *global_bindings : empty;
    }

    Frame &frame() { return frames.back(); }
    const Frame &frame() const { return frames.back(); }

    mem::ScopeId new_scope()
    {
        if ( _next_scope == std::numeric_limits< mem::ScopeId >::max() )
            throw EXEC_ERROR( "stack scope IDs exhausted" );

        return _next_scope++;
    }

    opt< u64 > new_stack_token( u64 limit )
    {
        if ( _next_stack_token == 0 || _next_stack_token > limit )
            return {};

        const auto token = _next_stack_token;
        // Zero permanently marks exhaustion, including the u64 maximum case.
        _next_stack_token = token == limit ? 0 : token + 1;
        return token;
    }

private:

    friend struct StateManager;

    Status _status = Status::Running;

    mem::ScopeId _next_scope = 1;
    u64 _next_stack_token = 1;
};

struct StateManager
{
    using ReleaseObserver = std::function< void( const State & ) >;

    struct Observer
    {
        virtual ~Observer() = default;
        virtual void created( const State & ) noexcept = 0;
        virtual void forked( const State &, const State & ) noexcept = 0;
        virtual void transitioned( const State &,
            State::Status previous ) noexcept = 0;
    };

    void observe( Observer *observer ) noexcept { _observer = observer; }

    explicit StateManager( ExecStatistics &stats, ReleaseObserver before_release = {} )
        : _stats( stats )
        , _before_release( std::move( before_release ) )
    {}

    State &create( mem::State memory )
    {
        if ( _next_id == max_value< u32 > )
            throw EXEC_ERROR( "execution state IDs exhausted" );

        auto state = make_ptr< State >( _next_id, std::move( memory ) );
        auto &created = *state;
        _states.emplace( _next_id, std::move( state ) );
        ++_next_id;

        count_created();
        if ( _observer )
            _observer->created( created );

        return created;
    }

    State &fork( const State &parent )
    {
        ASSERT( parent.status() == State::Status::Running,
            "cannot fork a terminal state" );

        if ( _next_id == max_value< u32 > )
            throw EXEC_ERROR( "execution state IDs exhausted" );

        auto child = make_ptr< State >( parent );
        child->id = _next_id;

        auto &created = *child;
        _states.emplace( _next_id, std::move( child ) );
        ++_next_id;

        count_created();
        if constexpr ( Statistics::enabled )
            ++_stats.forks;

        if ( _observer )
            _observer->forked( parent, created );

        return created;
    }

    void set_status( State &state, State::Status status )
    {
        ASSERT( find( state.id ) == &state,
            "state does not belong to this manager" );
        ASSERT( state._status == State::Status::Running
            || status != State::Status::Running,
                "cannot revive a terminal state" );

        const auto next_index = RunSummary::index( status );
        const auto previous = state._status;
        const bool retire = previous == State::Status::Running
            && status != State::Status::Running;

        opt< TerminalRecord > record;
        if ( state.terminal )
        {
            record.emplace( TerminalRecord{ status, state.depth,
                state.terminal->location, state.terminal->error } );
        }

        if ( retire )
            _retired.push_back( state.id );

        try
        {
            if ( record )
                _summary.terminals.insert_or_assign( state.id, std::move( *record ) );
        }
        catch ( ... )
        {
            if ( retire )
                _retired.pop_back();
            throw;
        }

        --_summary._counts[ RunSummary::index( previous ) ];
        ++_summary._counts[ next_index ];

        if constexpr ( Statistics::enabled )
        {
            --count( previous );
            ++count( status );
        }

        state._status = status;

        if ( _observer )
            _observer->transitioned( state, previous );
    }

    void finish_error( State &state, Terminal terminal )
    {
        ASSERT( find( state.id ) == &state,
            "state does not belong to this manager" );
        ASSERT( state.status() == State::Status::Running && !state.terminal,
            "state is already terminal" );
        ASSERT( terminal.guard.valid() && terminal.guard.is_bool(),
            "invalid terminal guard" );

        const auto status = terminal.error.is_incomplete()
            ? State::Status::Incomplete : State::Status::Error;
        auto previous_path = state.path_cond;

        try
        {
            state.path_cond.add( terminal.guard );
            state.terminal.emplace( std::move( terminal ) );
            set_status( state, status );
        }
        catch ( ... )
        {
            state.terminal.reset();
            state.path_cond = std::move( previous_path );
            throw;
        }
    }

    void reclaim_terminal_states()
    {
        for ( const auto id : _retired )
        {
            auto *state = find( id );
            if ( !state )
                continue;

            ASSERT( state->status() != State::Status::Running );
            if ( _before_release )
                _before_release( *state );

            _states.erase( id );
        }

        _retired.clear();
    }

    State *find( u32 id )
    {
        const auto entry = _states.find( id );
        return entry == _states.end() ? nullptr : entry->second.get();
    }

    const State *find( u32 id ) const
    {
        const auto entry = _states.find( id );
        return entry == _states.end() ? nullptr : entry->second.get();
    }

    const RunSummary &summary() const { return _summary; }

    const ExecStatistics &statistics() const
    {
        return _stats;
    }

    const auto &states() const { return _states; }

    void reset()
    {
        _retired.clear();
        _states.clear();
        _summary = {};
        _next_id = 0;
        _stats = {};
    }

private:

    std::unordered_map< u32, ptr< State > > _states;
    RunSummary _summary;
    u32 _next_id = 0;

    ExecStatistics &_stats;
    ReleaseObserver _before_release;
    Observer *_observer = nullptr;
    std::vector< u32 > _retired;

    void count_created()
    {
        ++_summary.states;
        ++_summary._counts[ RunSummary::index( State::Status::Running ) ];

        if constexpr ( Statistics::enabled )
        {
            ++_stats.states;
            ++_stats.running;
        }
    }

    u64 &count( State::Status status )
    {
        switch ( status )
        {
            case State::Status::Running:    return _stats.running;
            case State::Status::Completed:  return _stats.completed;
            case State::Status::Aborted:    return _stats.aborted;
            case State::Status::Covered:    return _stats.covered;
            case State::Status::Infeasible: return _stats.infeasible;
            case State::Status::Error:      return _stats.errors;
            case State::Status::Incomplete: return _stats.incomplete;
        }

        UNREACHABLE( "invalid execution state status" );
    }

    template< typename T >
    static constexpr T max_value = std::numeric_limits< T >::max();
};

} // namespace sala::sym
