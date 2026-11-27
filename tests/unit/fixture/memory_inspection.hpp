#pragma once

#include "mem/data.hpp"
#include "exec/state.hpp"


namespace sala::sym::test
{

struct MemoryInspection
{
    static mem::Data &data( mem::State &state )
    {
        return mem::memory_data( state );
    }

    static const mem::Data &data( const mem::State &state )
    {
        return mem::memory_data( state );
    }

    static mem::Data &data( exec::State &state )
    {
        return data( state.mem );
    }

    static const mem::Data &data( const exec::State &state )
    {
        return data( state.mem );
    }

    template< typename State >
    static auto &allocator( State &state )
    {
        return data( state ).allocator;
    }

    template< typename State >
    static auto &storage( State &state )
    {
        return data( state ).storage;
    }
};

} // namespace sala::sym::test
