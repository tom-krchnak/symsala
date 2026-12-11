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
        const auto address = *state.globals().statics.at( slot ).numeral_u64();
        u32 value = 0;
        for ( u32 i = 0; i < 4; ++i )
        {
            const auto byte = storage( state ).read( address + i );
            SYMSALA_CHECK( byte.initialized.is_true() );
            const auto bits = byte.value.numeral_u64();
            SYMSALA_CHECK( bits );
            value |= static_cast< u32 >( *bits ) << ( 8 * i );
        }
        return value;
    }
};

} // namespace sala::sym::test
