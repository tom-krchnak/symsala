#pragma once

#include "core/error.hpp"
#include "mem/allocator.hpp"
#include "mem/state.hpp"
#include "mem/storage/pages.hpp"


namespace sala::sym::mem
{

struct Data
{
    SparsePageStorage storage;
    Allocator allocator;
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
