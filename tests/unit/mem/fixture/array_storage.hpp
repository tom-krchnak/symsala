#pragma once

#include "mem/fixture/memory.hpp"
#include "mem/data.hpp"


namespace sala::sym::test
{

struct ArrayStorageFixture : MemoryFixture
{
    explicit ArrayStorageFixture( unsigned bits )
        : MemoryFixture( bits )
    {}

    void promote()
    {
        storage().promote();
        SYMSALA_CHECK( !storage().is_pages() );
    }

    void check_conditional_load( mem::Memory::Step< Expr > &step,
        const Expr &failure, const Expr &value )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( step[ 0 ].is_fault() );
        SYMSALA_CHECK_EQUAL( {
            .actual = step[ 0 ].fault().kind,
            .expected = mem::FaultKind::Uninitialized,
        } );
        SYMSALA_CHECK_EXPR( solvers, {
            .actual = step[ 0 ].guard,
            .expected = failure,
        } );
        SYMSALA_CHECK( step[ 1 ].is_success() );
        SYMSALA_CHECK_EXPR( solvers, {
            .actual = step[ 1 ].guard,
            .expected = !failure,
        } );
        SYMSALA_CHECK_EXPR( solvers, {
            .actual = step[ 1 ].value(),
            .expected = value,
        } );
    }
};

} // namespace sala::sym::test
