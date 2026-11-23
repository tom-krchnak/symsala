#pragma once

#include "expr/context.hpp"
#include "smt_be/provider.hpp"
#include "smt/solver.hpp"
#include "smt_be/types.hpp"


namespace sala::sym::smt
{

struct Context
{
    explicit Context( ProviderKind kind );
    explicit Context( ptr< backend::Provider > provider );
    ~Context();

    Context( const Context & ) = delete;
    Context &operator=( const Context & ) = delete;
    Context( Context && ) = delete;
    Context &operator=( Context && ) = delete;

    expr::Context &terms() noexcept { return _terms; }
    SolverFactory &solvers() noexcept { return _solvers; }

private:

    ptr< backend::Provider > _provider;

    expr::Context _terms;
    SolverFactory _solvers;
};


ptr< backend::Provider > make_z3();

} // namespace sala::sym::smt
