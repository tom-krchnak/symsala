#pragma once

#include "mem/fixture/memory.hpp"
#include "mem/data.hpp"


namespace sala::sym::test
{

struct SymbolicAllocatorFixture : MemoryFixture
{
    explicit SymbolicAllocatorFixture( unsigned bits )
        : MemoryFixture( bits )
    {}

    using MemoryFixture::allocate;
    std::vector< Expr > path;

    Expr extent()
    {
        return ctx.fresh( "size", ctx.bv_sort( memory.layout().ptr_bits ) );
    }

    mem::Allocator &allocator() { return mem::memory_data( state ).allocator; }

    template< typename T >
    T install( mem::Memory::Step< T > step )
    {
        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( step[ i ].is_success() )
            {
                path.push_back( step[ i ].guard );
                possible( ctx.bool_val( true ) );
                state = std::move( step[ i ].state() );
                return std::move( step[ i ].value() );
            }
        }
        throw ERROR( "expected a symbolic allocation success" );
    }

    Expr allocate_symbolic( const Expr &size, u64 alignment = 1,
        mem::StorageDuration duration = mem::StorageDuration::Heap, opt< mem::ScopeId > scope = {} )
    {
        return install( memory.allocate( memory.fork( state ),
            mem::AllocRequest{ .size = size, .alignment = alignment,
                .duration = duration, .scope = scope } ) ).base;
    }

    void equivalent( const Expr &actual, const Expr &expected )
    {
        auto solver = solvers.create();
        for ( const auto &assumption : path )
            solver.add( assumption );
        solver.add( actual != expected );
        SYMSALA_CHECK_EQUAL( solver.check(), smt::SolverStatus::UNSAT );
    }

    void possible( const Expr &condition, bool expected = true )
    {
        auto solver = solvers.create();
        for ( const auto &assumption : path )
            solver.add( assumption );
        solver.add( condition );
        SYMSALA_CHECK_EQUAL( solver.check(), expected ? smt::SolverStatus::SAT : smt::SolverStatus::UNSAT );
    }

    template< typename T >
    Expr success_guard( const mem::Memory::Step< T > &step )
    {
        auto guard = ctx.bool_val( false );
        for ( u64 i = 0; i < step.size(); ++i )
            if ( step[ i ].is_success() )
                guard = guard || step[ i ].guard;
        return guard.simplify();
    }

    template< typename T >
    Expr fault_guard( const mem::Memory::Step< T > &step, mem::FaultKind kind )
    {
        auto guard = ctx.bool_val( false );
        for ( u64 i = 0; i < step.size(); ++i )
            if ( step[ i ].is_fault() && step[ i ].fault().kind == kind )
                guard = guard || step[ i ].guard;
        return guard.simplify();
    }

    template< typename T >
    void check_partition( const mem::Memory::Step< T > &step )
    {
        auto covered = ctx.bool_val( false );
        for ( u64 i = 0; i < step.size(); ++i )
        {
            equivalent( covered && step[ i ].guard, ctx.bool_val( false ) );
            covered = covered || step[ i ].guard;
        }
        equivalent( covered, ctx.bool_val( true ) );
    }
};

} // namespace sala::sym::test
