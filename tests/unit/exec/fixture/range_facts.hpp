#pragma once

#include "exec/fixture/queries.hpp"
#include "exec/query/range_facts.hpp"


namespace sala::sym::test
{

struct RangeFactsFixture : QueriesFixture
{
    Expr bv( u64 value, u32 bits ) { return ctx.bv_val( value, bits ); }
    Expr symbol( u32 bits ) { return ctx.fresh( "value", ctx.bv_sort( bits ) ); }

    void check_equivalent( ExprComparison comparison, view< Expr > assumptions = {} )
    {
        auto solver = solver_with_path( solvers, assumptions );
        solver.add( comparison.actual != comparison.expected );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::UNSAT,
        } );
    }

    std::vector< Expr > square_facts( const Expr &condition )
    {
        std::vector< Expr > facts;
        exec::query_ranges::for_square_facts( condition,
            [ & ]( const Expr &fact ) { facts.push_back( fact ); } );
        return facts;
    }

    void check_implications( const Expr &condition, view< Expr > facts )
    {
        for ( const auto &fact : facts )
        {
            auto solver = solvers.create();
            solver.add( condition );
            solver.add( !fact );
            SYMSALA_CHECK_EQUAL( {
                .actual = solver.check(),
                .expected = smt::SolverStatus::UNSAT,
            } );
        }
    }
};

} // namespace sala::sym::test
