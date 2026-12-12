#pragma once

#include "exec/fixture/nondet.hpp"


namespace sala::sym::test
{

struct CompareFixture : NondetFixture
{
    using NondetFixture::NondetFixture;

    u32 comparison_function()
    {
        const auto ptr = pointer_bytes();
        return external( "memcmp", { ptr, ptr, ptr, ptr } );
    }

    u32 result_bits( const exec::State &state, u32 slot ) const
    {
        return static_cast< u32 >( read_concrete_le(
            state, state.globals().statics.at( slot ), 4 ) );
    }
};

} // namespace sala::sym::test
