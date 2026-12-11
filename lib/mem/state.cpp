#include "mem/state.hpp"
#include "mem/data.hpp"
#include "core/error.hpp"

#include <utility>


namespace sala::sym::mem
{

State::State( ptr< Data > data )
    : _data( std::move( data ) )
{}

Data &memory_data( State &state )
{
    ASSERT( state._data != nullptr, "empty memory state" );

    if ( !state._data.unique() )
        state._data = make_ref< Data >( *state._data );

    return *state._data;
}

const Data &memory_data( const State &state )
{
    ASSERT( state._data != nullptr, "empty memory state" );

    return *state._data;
}

} // namespace sala::sym::mem
