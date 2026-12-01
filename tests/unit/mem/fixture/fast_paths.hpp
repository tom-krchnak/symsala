#pragma once

#include "mem/fixture/memory.hpp"
#include "exec/fixture/query_failure.hpp"


namespace sala::sym::test
{

struct FastPathsFixture : MemoryFixture
{
    using MemoryFixture::MemoryFixture;

    void store_array_extracts( const Expr &address,
        const Expr &word, const Expr &initialized )
    {
        storage().promote();
        const auto base = address.simplify().numeral_u64();
        SYMSALA_CHECK( base.has_value() );
        for ( u64 i = 0; i < word.width() / 8; ++i )
        {
            storage().array().write( pointer( *base + i ),
                { word.extract( i * 8 + 7, i * 8 ), initialized } );
        }
    }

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
