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
        return symbolic_pointer( "size" );
    }

    template< typename T >
    T install( mem::Memory::Step< T > step )
    {
        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( !step[ i ].is_success() )
                continue;

            path.push_back( step[ i ].guard );
            check_possible( ctx.bool_val( true ) );
            state = std::move( step[ i ].state() );

            return std::move( step[ i ].value() );
        }

        throw ERROR( "expected a symbolic allocation success" );
    }

    Expr allocate_symbolic( const Expr &size, u64 alignment = 1,
        mem::StorageDuration duration = mem::StorageDuration::Heap,
        opt< mem::ScopeId > scope = {} )
    {
        mem::AllocRequest request
        {
            .size = size,
            .alignment = alignment,
            .duration = duration,
            .scope = scope
        };

        auto step = memory.allocate( memory.fork( state ), request );
        return install( std::move( step ) ).base;
    }

    void check_byte( ByteComparison comparison )
    {
        test::check_byte( solvers, comparison, path );
    }

    void check_equivalent( ExprComparison comparison )
    {
        const auto &[ actual, expected ] = comparison;
        auto solver = solver_with_path( solvers, path );
        solver.add( actual != expected );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::UNSAT,
        } );
    }

    void check_possible( const Expr &condition, bool expected = true )
    {
        auto solver = solver_with_path( solvers, path );
        solver.add( condition );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = expected
                ? smt::SolverStatus::SAT
                : smt::SolverStatus::UNSAT,
        } );
    }

    template< typename T, typename Predicate >
    Expr guard_where( const mem::Memory::Step< T > &step, Predicate matches )
    {
        auto guard = ctx.bool_val( false );

        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( matches( step[ i ] ) )
                guard = guard || step[ i ].guard;
        }

        return guard.simplify();
    }

    template< typename T >
    Expr success_guard( const mem::Memory::Step< T > &step )
    {
        return guard_where( step,
            [ ]( const auto &outcome ) { return outcome.is_success(); } );
    }

    template< typename T >
    Expr fault_guard( const mem::Memory::Step< T > &step, mem::FaultKind kind )
    {
        return guard_where( step, [ kind ]( const auto &outcome )
            { return outcome.is_fault() && outcome.fault().kind == kind; } );
    }

    template< typename T >
    Expr incomplete_guard( const mem::Memory::Step< T > &step, mem::IncompleteKind kind )
    {
        return guard_where( step, [ kind ]( const auto &outcome )
            { return outcome.is_incomplete()
                && outcome.incomplete().kind == kind; } );
    }

    template< typename T >
    void check_partition( const mem::Memory::Step< T > &step )
    {
        auto covered = ctx.bool_val( false );

        for ( u64 i = 0; i < step.size(); ++i )
        {
            check_equivalent( {
                .actual = covered && step[ i ].guard,
                .expected = ctx.bool_val( false ),
            } );

            covered = covered || step[ i ].guard;
        }

        check_equivalent( {
            .actual = covered,
            .expected = ctx.bool_val( true ),
        } );
    }
};

} // namespace sala::sym::test
