#pragma once

#include "core/error.hpp"
#include "mem/data.hpp"

#include <utility>


namespace sala::sym::mem
{

struct State
{
    State() = default;

    explicit State( ptr< Data > data )
        : _data( std::move( data ) )
    {}

    ~State() = default;

    State( const State & ) = default;
    State &operator=( const State & ) = default;

    State( State && ) noexcept = default;
    State &operator=( State && ) noexcept = default;

    [[nodiscard]] bool has_storage() const { return _data != nullptr; }

private:

    ref< Data > _data;

    friend Data &memory_data( State & );
    friend const Data &memory_data( const State & );

};

inline Data &memory_data( State &state )
{
    ASSERT( state._data != nullptr, "empty memory state" );

    if ( !state._data.unique() )
        state._data = make_ref< Data >( *state._data );

    return *state._data;
}

inline const Data &memory_data( const State &state )
{
    ASSERT( state._data != nullptr, "empty memory state" );

    return *state._data;
}

} // namespace sala::sym::mem
