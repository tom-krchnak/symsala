#pragma once

#include "smt/solver.hpp"
#include "mem/error.hpp"

#include <string>
#include <variant>


namespace sala::sym::exec
{

struct QueryUnsatisfiable {};

enum class QueryFailureKind
{
    Unknown,
    Timeout,
    Unsupported,
    Failure,
};

struct QueryFailure
{
    QueryFailureKind kind;
    std::string reason;
};

mem::Incomplete to_incomplete( const QueryFailure & );

template< typename T >
using QueryResult = std::variant< T, QueryUnsatisfiable, QueryFailure >;

struct Queries
{
    explicit Queries( smt::SolverFactory &solvers );

    Expr::Context &expr_ctx() const { return _solvers.terms(); }

    // SAT(assumptions && condition); false includes an inconsistent path.
    QueryResult< bool > may_be_true( const Expr &, view< Expr > assumptions = {} );

    // UNSAT(assumptions && !condition); vacuously true on an inconsistent path.
    QueryResult< bool > must_be_true( const Expr &, view< Expr > assumptions = {} );

    // One model value, not a proof of uniqueness.
    QueryResult< Expr > get_value( const Expr &, view< Expr > assumptions = {} );

private:

    void check_expr( const Expr & ) const;
    void reset( view< Expr > assumptions );

    QueryFailure unknown() const;

    smt::SolverFactory &_solvers;
    smt::Solver _solver;
};

} // namespace sala::sym::exec
