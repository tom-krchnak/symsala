#pragma once

#include "framework.hpp"
#include "exec/fixture/path_cond.hpp"
#include "exec/queries.hpp"


namespace sala::sym::test
{

struct QueriesFixture : PathCondFixture
{
    static bool answer( const exec::QueryResult< bool > &result )
    {
        const auto *answer = std::get_if< bool >( &result );
        SYMSALA_CHECK( answer );
        return *answer;
    }

    static Expr value( const exec::QueryResult< Expr > &result )
    {
        const auto *value = std::get_if< Expr >( &result );
        SYMSALA_CHECK( value );
        return *value;
    }

    exec::Queries queries{ solvers };
};

} // namespace sala::sym::test
