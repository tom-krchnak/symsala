#pragma once

#include "analysis/test_case.hpp"
#include "core/types.hpp"
#include "core/program.hpp"
#include "expr/expr.hpp"
#include "exec/path_cond.hpp"
#include "exec/frame_bindings.hpp"
#include "exec/external/operation.hpp"
#include "core/statistics.hpp"
#include "utils/chunked.hpp"
#include <mem/memory.hpp>

#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace sala::sym::exec
{

struct StackCheckpoint
{
    u64 token;
    u64 dynamic_count;
};

struct Frame
{
    ProgramLocation loc{};

    mem::ScopeId scope = 0;
    std::vector< mem::ScopeId > dynamic_scopes;
    std::vector< StackCheckpoint > checkpoints;

    ref< const FrameBindings > bindings;

    const FrameBindings &addresses() const
    {
        static const FrameBindings empty;
        return bindings ? *bindings : empty;
    }

    const Expr &local_address( u64 index ) const
    {
        return addresses().local_address( index );
    }

    const Expr &parameter_address( u64 index ) const
    {
        return addresses().parameter_address( index );
    }

    const std::vector< Expr > &locals() const { return addresses().locals(); }
    const std::vector< Expr > &params() const { return addresses().params(); }
};

struct ProgramError
{
    std::string reason;
};

struct Terminal
{
    struct Error
    {
        Error( ProgramError error )
            : _data( std::move( error ) )
        {}

        Error( mem::Error error )
            : _data( std::move( error ) )
        {}

        Error( mem::Fault fault )
            : Error( mem::Error( std::move( fault ) ) )
        {}

        Error( mem::Incomplete incomplete )
            : Error( mem::Error( std::move( incomplete ) ) )
        {}

        [[nodiscard]] bool is_program_error() const
        {
            return std::holds_alternative< ProgramError >( _data );
        }

        [[nodiscard]] bool is_fault() const
        {
            return !is_program_error() && memory_error().is_fault();
        }

        [[nodiscard]] bool is_incomplete() const
        {
            return !is_program_error() && memory_error().is_incomplete();
        }

        const ProgramError &program_error() const
        {
            ASSERT( is_program_error(), "terminal error is not a program error" );
            return std::get< ProgramError >( _data );
        }

        const mem::Fault &fault() const
        {
            return memory_error().fault();
        }

        const mem::Incomplete &incomplete() const
        {
            return memory_error().incomplete();
        }

        const std::string &reason() const
        {
            return is_program_error() ? program_error().reason : memory_error().reason();
        }

    private:

        const mem::Error &memory_error() const
        {
            ASSERT( !is_program_error(), "terminal error is not a memory error" );
            return std::get< mem::Error >( _data );
        }

        std::variant< ProgramError, mem::Error > _data;
    };

    Expr guard;
    opt< ProgramLocation > location;
    Error error;
};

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
    enum class Status
    {
        Running,
        Completed,
        Aborted,
        Covered,
        Infeasible,
        Error,
        Incomplete,
    };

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
    std::vector< Frame > frames;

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

        _states.push_back( make_ptr< State >( _next_id++, std::move( memory ) ) );
        count_created();
        if ( _observer )
            _observer->created( *_states.back() );

        return *_states.back();
    }

    State &fork( const State &parent )
    {
        ASSERT( parent.status() == State::Status::Running,
            "cannot fork a terminal state" );

        if ( _next_id == max_value< u32 > )
            throw EXEC_ERROR( "execution state IDs exhausted" );

        auto child = make_ptr< State >( parent );
        child->id = _next_id++;

        _states.push_back( std::move( child ) );

        count_created();
        if constexpr ( Statistics::enabled )
            ++_stats.forks;

        if ( _observer )
            _observer->forked( parent, *_states.back() );

        return *_states.back();
    }

    void set_status( State &state, State::Status status )
    {
        ASSERT( state.id < _states.size() && _states[ state.id ].get() == &state,
            "state does not belong to this manager" );

        if constexpr ( Statistics::enabled )
        {
            auto &next = count( status );
            --count( state._status );
            ++next;
        }

        const bool release_payload = state._status == State::Status::Running
            && status != State::Status::Running && status != State::Status::Covered;

        if ( release_payload )
            _retired.push_back( &state );

        const auto previous = state._status;
        state._status = status;

        if ( _observer )
            _observer->transitioned( state, previous );
    }

    void release_terminal_payloads()
    {
        for ( auto *state : _retired )
        {
            ASSERT( state->status() != State::Status::Running );
            if ( _before_release )
                _before_release( *state );

            state->mem = {};
            state->path_cond = {};
            state->global_bindings.reset();
            std::vector< Frame >{}.swap( state->frames );
            state->inputs = {};
            state->external.reset();
        }

        _retired.clear();
    }

    const ExecStatistics &statistics() const
    {
        return _stats;
    }

    const auto &states() const { return _states; }

    void reset()
    {
        _retired.clear();
        _states.clear();
        _next_id = 0;
        _stats = {};
    }

private:

    std::vector< ptr< State > > _states;
    u32 _next_id = 0;

    ExecStatistics &_stats;
    ReleaseObserver _before_release;
    Observer *_observer = nullptr;
    std::vector< State * > _retired;

    void count_created()
    {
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
