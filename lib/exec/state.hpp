#pragma once

#include "core/types.hpp"
#include "core/program.hpp"
#include "expr/expr.hpp"
#include "exec/path_cond.hpp"
#include <mem/memory.hpp>

#include <limits>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace sala::sym::exec
{

struct Frame
{
    ProgramLocation loc{};

    mem::ScopeId scope = 0;
    std::vector< mem::ScopeId > dynamic_scopes;

    std::vector< Expr > locals;
    std::vector< Expr > params;
};

struct ProgramError
{
    std::string reason;
};

struct Terminal
{
    using Error = std::variant< ProgramError, mem::Fault, mem::Incomplete >;

    Expr guard;
    opt< ProgramLocation > location;
    Error error;
};

struct State
{
    enum class Status
    {
        Running,
        Completed,
        Infeasible,
        Error,
        Incomplete,
    };

    State( u32 id, mem::State mem )
        : id( id )
        , mem( std::move( mem ) )
    {}

    u32 id;

    Status status = Status::Running;
    opt< Terminal > terminal;

    PathCond path_cond;
    mem::State mem;

    std::vector< Expr > constants;
    std::vector< Expr > statics;
    std::vector< Frame > frames;

    Frame &frame() { return frames.back(); }
    const Frame &frame() const { return frames.back(); }

    mem::ScopeId new_scope()
    {
        if ( _next_scope == std::numeric_limits< mem::ScopeId >::max() )
            throw ERROR( "stack scope IDs exhausted" );

        return _next_scope++;
    }

private:

    mem::ScopeId _next_scope = 1;
};

struct StateManager
{
    State &create( mem::State memory )
    {
        if ( _next_id == max_value< u32 > )
            throw ERROR( "execution state IDs exhausted" );

        _states.push_back( make_ptr< State >( _next_id++, std::move( memory ) ) );
        return *_states.back();
    }

    State &fork( const State &parent )
    {
        ASSERT( parent.status == State::Status::Running,
            "cannot fork a terminal state" );

        if ( _next_id == max_value< u32 > )
            throw ERROR( "execution state IDs exhausted" );

        auto child = make_ptr< State >( parent );
        child->id = _next_id++;

        _states.push_back( std::move( child ) );
        return *_states.back();
    }

    const auto &states() const { return _states; }

    void reset()
    {
        _states.clear();
        _next_id = 0;
    }

private:

    std::vector< ptr< State > > _states;
    u32 _next_id = 0;

    template< typename T >
    static constexpr T max_value = std::numeric_limits< T >::max();
};

} // namespace sala::sym