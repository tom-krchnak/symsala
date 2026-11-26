#pragma once

#include "framework.hpp"
#include "exec/fixture/path_cond.hpp"
#include "exec/query/queries.hpp"


namespace sala::sym::test
{

struct QueriesFixture : PathCondFixture
{
    static bool answer( const exec::QueryResult< bool > &result )
    {
        SYMSALA_CHECK( result.has_value() );
        return result.value();
    }

    static Expr value( const exec::QueryResult< Expr > &result )
    {
        SYMSALA_CHECK( result.has_value() );
        return result.value();
    }

    Statistics _stats;
    exec::Queries queries{ solvers, _stats.solver };
};

} // namespace sala::sym::test
