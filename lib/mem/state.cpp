#include "mem/state.hpp"
#include "mem/storage.hpp"


namespace sala::sym::mem
{

static ptr< mem::Data > copy_ptr( const ptr< mem::Data > &data )
{
    return data ? make_ptr< mem::Data >( *data ) : nullptr;
}

State::State() = default;

State::~State() = default;

State::State( State && ) noexcept = default;
State &State::operator=( State && ) noexcept = default;

State::State( ptr< mem::Data > data )
    : _data( std::move( data ) )
{}

State::State( const State &state )
    : _data( copy_ptr( state._data ) )
{}

State &State::operator=( const State &state )
{
    if ( this != &state )
        _data = copy_ptr( state._data );

    return *this;
}

} // namespace sala::sym
