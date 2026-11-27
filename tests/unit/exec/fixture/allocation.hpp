#pragma once

#include "exec/fixture/executor.hpp"


namespace sala::sym::test
{

struct AllocationFixture : ExecutorFixture
{
    using ExecutorFixture::ExecutorFixture;

    // Inspect stored pointer bytes even after their frame has been retired.
    u64 pointer_value( const exec::State &state, const Expr &slot ) const
    {
        const auto address = slot.numeral_u64();
        SYMSALA_CHECK( address );

        const auto &storage = mem::memory_data( state.mem ).storage;
        u64 value = 0;

        for ( u32 i = 0; i < program.num_cpu_bits() / 8; ++i )
        {
            const auto byte = storage.read( *address + i );
            SYMSALA_CHECK( byte.initialized.is_true() );

            const auto bits = byte.value.numeral_u64();
            SYMSALA_CHECK( bits );

            value |= *bits << ( 8 * i );
        }

        return value;
    }
};

} // namespace sala::sym::test
