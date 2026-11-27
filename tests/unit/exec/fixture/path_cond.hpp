#pragma once

#include "exec/path_cond.hpp"
#include "smt/context.hpp"
#include "fixture/solver.hpp"


namespace sala::sym::test
{

struct PathCondFixture
{
    smt::SolverStatus check( const exec::PathCond &constraints )
    {
        auto solver = solver_with_path( solvers, constraints.constraints() );
        return solver.check();
    }

    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();
    smt::SolverFactory &solvers = owner.solvers();
    exec::PathCond path;
};

} // namespace sala::sym::test
