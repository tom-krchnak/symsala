#pragma once

#include "fixture/solver.hpp"
#include "mem/storage/array.hpp"


namespace sala::sym::test
{

using ByteComparison = Comparison< mem::StorageByte >;

inline void check_byte( smt::SolverFactory &solvers, ByteComparison comparison,
    view< Expr > path = {} )
{
    const auto &[ actual, expected ] = comparison;
    auto solver = solver_with_path( solvers, path );
    solver.add( ( actual.value != expected.value )
        || ( actual.initialized != expected.initialized ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = solver.check(),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

} // namespace sala::sym::test
