#pragma once

#include "eval/fixture/evaluator.hpp"


namespace sala::sym::test
{

struct AllocationPolicyFixture : EvaluatorFixture
{
    explicit AllocationPolicyFixture( unsigned bits,
        AllocFail policy = AllocFail::MayFail )
        : EvaluatorFixture( { test::pointer_bytes( bits ), 4 }, {}, bits )
    {
        config.alloc_failure = policy;
    }

    Expr live_base( const exec::State &state, const Expr &base )
    {
        return MemoryInspection::live_base( state, config.layout, base );
    }

    void check_equivalent( view< Expr > path, ExprComparison comparison )
    {
        auto solver = solver_with_path( solvers, path );
        solver.add( comparison.actual != comparison.expected );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::UNSAT,
        } );
    }

    void check_equivalent( const exec::State &state, ExprComparison comparison )
    {
        check_equivalent( state.path_cond.constraints(), comparison );
    }

    template< typename T >
    void check_partition( view< Expr > path,
        const exec::MemoryOutcomes< T > &outcomes )
    {
        auto covered = ctx.FALSE;
        for ( const auto &outcome : outcomes )
        {
            check_equivalent( path, {
                .actual = covered && outcome.guard,
                .expected = ctx.FALSE,
            } );
            covered = covered || outcome.guard;
        }
        check_equivalent( path, {
            .actual = covered,
            .expected = ctx.TRUE,
        } );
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

};

} // namespace sala::sym::test
