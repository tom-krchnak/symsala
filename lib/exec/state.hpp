#pragma once

#include "core/types.hpp"
#include "expr/expr.hpp"
#include "mem/memory.hpp"

#include <utility>
#include <variant>
#include <vector>

namespace sala::sym::exec
{

struct Frame
{
    u32 function = 0;
    u32 block = 0;
    u32 instruction = 0;

    std::vector< Expr > locals;
    std::vector< Expr > params;
};

struct State
{
    State( u32 id, mem::State mem )
        : id( id )
        , mem( std::move( mem ) )
    {}

    u32 id;
    mem::State mem;

    std::vector< Expr > constants;
    std::vector< Expr > statics;
    std::vector< Frame > frames;

    Frame &frame() { return frames.back(); }
    const Frame &frame() const { return frames.back(); }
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
        if ( _next_id == max_value< u32 > )
            throw ERROR( "execution state IDs exhausted" );

        auto child = make_ptr< State >( parent );
        child->id = _next_id++;

        _states.push_back( std::move( child ) );
        return *_states.back();
    }

    const auto &states() const { return _states; }

private:

    std::vector< ptr< State > > _states;
    u32 _next_id = 0;

    template< typename T >
    static constexpr T max_value = std::numeric_limits< T >::max();
};

} // namespace sala::sym