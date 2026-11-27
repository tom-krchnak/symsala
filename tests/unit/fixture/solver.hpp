#pragma once

#include "framework.hpp"
#include "exec/query/queries.hpp"
#include "exec/state.hpp"


namespace sala::sym::test
{

inline smt::Solver solver_with_path( smt::SolverFactory &solvers, view< Expr > path )
{
    auto solver = solvers.create();

    for ( const auto &constraint : path )
        solver.add( constraint );

    return solver;
}

inline bool feasible( exec::Queries &queries, const exec::State &state )
{
    const auto result = queries.may_be_true( queries.expr_ctx().TRUE,
        state.path_cond.constraints() );

    SYMSALA_CHECK( result.has_value() );
    return result.value();
}

} // namespace sala::sym::test
