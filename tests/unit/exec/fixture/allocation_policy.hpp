#pragma once

#include "eval/fixture/evaluator.hpp"


namespace sala::sym::test
{

struct AllocationPolicyFixture : EvaluatorFixture
{
    explicit AllocationPolicyFixture( unsigned bits,
        AllocFail policy = AllocFail::MayFail )
        : EvaluatorFixture( { bits / 8, 4 }, {}, bits )
    {
        config.alloc_failure = policy;
    }

    Expr extent( u64 bytes )
    {
        return ctx.bv_val( bytes, config.layout.ptr_bits );
    }

    exec::MemoryOutcomes< Expr > heap( exec::State &state, const Expr &size,
        mem::InitialContents contents = mem::InitialContents::Uninitialized )
    {
        return memory->allocate_heap( state, mem::AllocRequest{
            .size = size, .contents = contents } );
    }

    exec::MemoryOutcomes< Expr > resize( const Expr &address, const Expr &size )
    {
        exec::MemoryAccess &access = *memory;
        return access.reallocate( *state, address, size );
    }

    bool feasible( const exec::State &state )
    {
        const auto query = queries.may_be_true( ctx.TRUE,
            state.path_cond.constraints() );

        SYMSALA_CHECK( query.has_value() );
        return query.value();
    }
};

} // namespace sala::sym::test
