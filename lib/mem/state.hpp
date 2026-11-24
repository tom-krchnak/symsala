#pragma once

#include "core/error.hpp"
#include "mem/storage.hpp"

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

    State( const State &state )
        : _data( copy_ptr( state._data ) )
    {}

    State &operator=( const State &state )
    {
        if ( this != &state )
            _data = copy_ptr( state._data );

        return *this;
    }

    State( State && ) noexcept = default;
    State &operator=( State && ) noexcept = default;

    [[nodiscard]] bool has_storage() const { return _data != nullptr; }

private:

    ptr< Data > _data;

    friend Data &memory_data( State & );
    friend const Data &memory_data( const State & );

    static ptr< Data > copy_ptr( const ptr< Data > &data )
    {
        return data ? make_ptr< Data >( *data ) : nullptr;
    }
};

inline Data &memory_data( State &state )
{
    if ( !state._data )
        throw ERROR( "empty memory state" );

    return *state._data;
}

inline const Data &memory_data( const State &state )
{
    if ( !state._data )
        throw ERROR( "empty memory state" );

    return *state._data;
}

} // namespace sala::sym::mem
