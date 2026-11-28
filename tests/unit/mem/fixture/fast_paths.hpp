#pragma once

#include "mem/fixture/memory.hpp"
#include "exec/fixture/query_failure.hpp"


namespace sala::sym::test
{

struct FastPathsFixture : MemoryFixture
{
    using MemoryFixture::MemoryFixture;

    void check_same_byte( Comparison< mem::Byte > comparison )
    {
        const auto &actual = comparison.actual;
        const auto &expected = comparison.expected;
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.kind(),
            .expected = expected.kind(),
        } );
        if ( actual.is_concrete() )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.concrete(),
                .expected = expected.concrete(),
            } );
        }
        else if ( actual.is_symbolic() )
            SYMSALA_CHECK( actual.symbolic().identical( expected.symbolic() ) );
    }
};

} // namespace sala::sym::test
