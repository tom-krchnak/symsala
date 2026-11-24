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

    mem::ByteStorage &storage()
    {
        return mem::memory_data( state ).storage;
    }

    mem::StorageByte byte( u64 value, bool initialized = true )
    {
        return { ctx.bv_val( value, 8 ), ctx.bool_val( initialized ) };
    }

    Expr symbolic_pointer()
    {
        return ctx.fresh( "address", ctx.bv_sort( memory.layout().ptr_bits ) );
    }

    void check_byte( const mem::StorageByte &actual, const Expr &value,
        const Expr &initialized )
    {
        SYMSALA_CHECK_EXPR( solvers, actual.value, value );
        SYMSALA_CHECK_EXPR( solvers, actual.initialized, initialized );
    }

    void check_byte( const mem::StorageByte &actual,
            u64 value, bool initialized = true )
    {
        check_byte( actual, ctx.bv_val( value, 8 ), ctx.bool_val( initialized ) );
    }

    void promote()
    {
        storage().promote();
        SYMSALA_CHECK( !storage().is_pages() );
    }

    void check_conditional_load( mem::Memory::Step< Expr > &step,
        const Expr &failure, const Expr &value )
    {
        SYMSALA_CHECK_EQUAL( step.size(), 2u );
        SYMSALA_CHECK( step[ 0 ].is_fault() );
        SYMSALA_CHECK_EQUAL( step[ 0 ].fault().kind,
            mem::FaultKind::Uninitialized );
        SYMSALA_CHECK_EXPR( solvers, step[ 0 ].guard, failure );
        SYMSALA_CHECK( step[ 1 ].is_success() );
        SYMSALA_CHECK_EXPR( solvers, step[ 1 ].guard,
            ctx.make( Expr::Op::Not, failure ) );
        SYMSALA_CHECK_EXPR( solvers, step[ 1 ].value(), value );
    }
};

} // namespace sala::sym::test
