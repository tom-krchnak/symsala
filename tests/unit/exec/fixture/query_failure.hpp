#pragma once

#include "framework.hpp"
#include "fixture/backend_faults.hpp"
#include "exec/query/queries.hpp"
#include "utils/string.hpp"


namespace sala::sym::test
{

struct QueryFailureFixture : BackendFaultFixture
{
    void fail_at( QueryStage stage,
        exec::QueryFailureKind kind = exec::QueryFailureKind::Failure )
    {
        faults.stage = stage;
        faults.unsupported = kind == exec::QueryFailureKind::Unsupported;
    }

    template< typename T >
    void check_failure( const exec::QueryResult< T > &result, exec::QueryFailureKind kind )
    {
        SYMSALA_CHECK( result.is_failure() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.failure().kind,
            .expected = kind,
        } );
        SYMSALA_CHECK( util::contains( result.failure().reason, faults.reason ) );
    }

    void check_recovered()
    {
        faults.unknown = false;
        const auto result = queries.may_be_true( ctx.bool_val( true ) );

        SYMSALA_CHECK( result.has_value() );
        SYMSALA_CHECK( result.value() );
    }

    Statistics _stats;
    exec::Queries queries{ owner.solvers(), _stats.solver };
};

} // namespace sala::sym::test
