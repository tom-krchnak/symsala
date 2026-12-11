#pragma once

#include "exec/query/result.hpp"
#include "exec/query/observer.hpp"
#include "core/statistics.hpp"
#include "smt/solver.hpp"

#include <array>
#include <vector>


namespace sala::sym::exec
{

struct PathCond;

struct BranchQuery
{
    Expr guard;
    QueryResult< bool > result = false;
};

// False arm first, then true arm.
using BranchQueries = std::array< BranchQuery, 2 >;

struct Queries
{
    Queries( smt::SolverFactory &solvers, SolverStatistics &stats );

    void observe( QueryObserver *observer ) noexcept
    {
        _observer = observer;
    }

    Expr::Context &expr_ctx() const
    {
        return _solvers.terms();
    }

    // SAT(assumptions && condition); false includes an inconsistent path.
    QueryResult< bool > may_be_true( const Expr &, view< Expr > assumptions = {} );

    QueryResult< bool > may_be_true_on_path( const Expr &, const PathCond & );
    BranchQueries check_branch( const Expr &, const PathCond & );

    // UNSAT(assumptions && !condition); vacuously true on an inconsistent path.
    QueryResult< bool > must_be_true( const Expr &, view< Expr > assumptions = {} );

    QueryResult< Expr > get_value( const Expr &, view< Expr > assumptions = {} );

    QueryResult< std::vector< Expr > > get_values( view< Expr >,
        view< Expr > assumptions = {} );

private:

    void check_expr( const Expr & ) const;
    void reset( view< Expr > assumptions, bool search = false );
    QueryResult< bool > check_branch_arm( const Expr &, const PathCond &, bool reuse_prefix );

    QueryFailure unknown() const;

    smt::SolverFactory &_solvers;
    smt::Solver _solver;

    SolverStatistics &_stats;
    QueryObserver *_observer = nullptr;
};

} // namespace sala::sym::exec
