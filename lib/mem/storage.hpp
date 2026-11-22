#pragma once

#include "core/error.hpp"
#include "mem/memory.hpp"
#include "mem/storage/pages.hpp"

#include <vector>


namespace sala::sym::mem
{

struct Object
{
    ObjectId id;

    u64 base;
    u64 size;

    StorageDuration duration;
    opt< ScopeId > scope;
    Permissions permissions;
};

struct Data
{
    SparsePageStorage storage;
    std::vector< Object > objects;

    u64 next_address = 1;
    ObjectId next_object = 1;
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
