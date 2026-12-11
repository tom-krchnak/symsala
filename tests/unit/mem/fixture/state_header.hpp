#pragma once

#include "framework.hpp"
#include "mem/memory.hpp"


namespace sala::sym::test
{

struct StateHeaderFixture
{
    explicit StateHeaderFixture( u32 bits )
        : memory( ctx, TargetLayout{ .ptr_bits = bits } )
    {}

    template< typename T >
    T accept( mem::State &state, mem::Memory::Step< T > step )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( step[ 0 ].is_success() );
        state = std::move( step[ 0 ].state() );
        return std::move( step[ 0 ].value() );
    }

    u64 load( mem::State &state, const Expr &address )
    {
        auto value = accept( state, memory.load( memory.fork( state ), address,
            mem::LoadSpec{
                .access = { .value_bits = 8, .byte_extent = 1 },
                .enable = ctx.TRUE } ) );
        const auto numeral = value.numeral_u64();
        SYMSALA_CHECK( numeral );
        return *numeral;
    }

    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();
    mem::Memory memory;
};

} // namespace sala::sym::test
