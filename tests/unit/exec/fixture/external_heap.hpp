#pragma once

#include "exec/fixture/external.hpp"


namespace sala::sym::test
{

struct ExternalHeapFixture : ExternalFixture
{
    using ExternalFixture::ExternalFixture;

    u32 heap_function( const std::string &name )
    {
        const auto ptr = pointer_bytes();
        return external( name, { ptr, ptr, ptr } );
    }

    auto heap_records( const exec::State &state ) const
    {
        auto view = allocator( state );
        view.promote( state.globals().statics.at( 0 ).ctx(), config.layout );

        std::vector< mem::SymbolicAllocator::Allocation > heap;
        for ( const auto &record : view.symbolic().allocations() )
        {
            if ( record.duration == mem::StorageDuration::Heap )
                heap.push_back( record );
        }

        return heap;
    }
};

} // namespace sala::sym::test
