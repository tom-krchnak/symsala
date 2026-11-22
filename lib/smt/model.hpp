#pragma once

#include "expr/context.hpp"
#include "expr/expr.hpp"


namespace sala::sym::smt
{

namespace backend
{
    struct Model;
} // namespace backend;


struct Model
{
    ~Model();

    Model( Model && ) noexcept;
    Model &operator=( Model && ) noexcept;
    Model( const Model & ) = delete;
    Model &operator=( const Model & ) = delete;

    [[nodiscard]] Expr eval( const Expr &expr, bool completion = true ) const;
    [[nodiscard]] bool eval_bool( const Expr &expr ) const;
    [[nodiscard]] std::string eval_bv( const Expr &expr ) const;

private:

    expr::Context *_ctx;
    ptr< backend::Model > _impl;

    Model( expr::Context *ctx, ptr< backend::Model > impl );

    friend struct Solver;
};

} // namespace sala::sym::smt
