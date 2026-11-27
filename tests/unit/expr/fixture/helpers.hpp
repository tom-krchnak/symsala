#pragma once

#include "framework.hpp"
#include "expr/context.hpp"
#include "expr/expr.hpp"


namespace sala::sym::test
{

struct ExprHelpersFixture
{
    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();
    smt::SolverFactory &solvers = owner.solvers();

    Expr bv( u64 value, u32 width = 8 ) { return ctx.bv_val( value, width ); }
    Expr symbolic() { return ctx.fresh( "value", ctx.bv_sort( 8 ) ); }

    void check( ExprComparison comparison )
    {
        SYMSALA_CHECK_EXPR( solvers, comparison );
    }
};

} // namespace sala::sym::test
