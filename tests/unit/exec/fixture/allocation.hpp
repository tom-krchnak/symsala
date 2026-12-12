#pragma once

#include "exec/fixture/executor.hpp"


namespace sala::sym::test
{

struct AllocationFixture : ExecutorFixture
{
    using ExecutorFixture::ExecutorFixture;

    u64 local_pointer( const exec::State &state, u32 index ) const
    {
        return pointer_value( state, state.frame().locals().at( index ) );
    }

    u64 static_pointer( const exec::State &state, u32 index ) const
    {
        return pointer_value( state, state.globals().statics.at( index ) );
    }

    // Inspect stored pointer bytes even after their frame has been retired.
    u64 pointer_value( const exec::State &state, const Expr &slot ) const
    {
        return read_concrete_le( state, slot, pointer_bytes() );
    }
};

} // namespace sala::sym::test
