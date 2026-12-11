#pragma once

#include "expr/expr.hpp"
#include "smt/model.hpp"


namespace sala::sym::smt
{

namespace backend
{
    struct Solver;
    struct Provider;
} // namespace backend


struct Solver
{
    ~Solver();

    Solver( Solver && ) noexcept;
    Solver &operator=( Solver && ) noexcept;
    Solver( const Solver & ) = delete;
    Solver &operator=( const Solver & ) = delete;

    void reset();
    void add( const Expr &assertion );

    void prepare_model_terms( view< Expr > terms );
    void prepare_check();
    void finish_check();

    [[nodiscard]] SolverStatus check();
    [[nodiscard]] bool supports_assumptions() const;
    [[nodiscard]] SolverStatus check_assuming( const Expr & );
    [[nodiscard]] std::string reason_unknown() const;
    [[nodiscard]] Model model() const;

    [[nodiscard]] expr::Context &ctx() const noexcept { return *_ctx; }

private:

    expr::Context *_ctx;
    ptr< backend::Solver > _impl;
    bool _prepared = false;

    Solver( expr::Context &, ptr< backend::Solver > );
    SolverStatus check_impl( opt< ExprHandle > assumption );

    friend struct SolverFactory;
};

struct SolverFactory
{
    SolverFactory( const SolverFactory & ) = delete;
    SolverFactory &operator=( const SolverFactory & ) = delete;
    SolverFactory( SolverFactory && ) = delete;
    SolverFactory &operator=( SolverFactory && ) = delete;

    [[nodiscard]] expr::Context &terms() const noexcept { return *_terms; }

    [[nodiscard]] Solver create() const;

private:

    backend::Provider &_provider;
    expr::Context *_terms;

    explicit SolverFactory( backend::Provider &provider, expr::Context &terms ) noexcept;

    friend struct Context;
};

} // namespace sala::sym::smt
