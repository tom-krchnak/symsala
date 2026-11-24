#include "exec/queries.hpp"

#include "core/error.hpp"
#include "expr/context.hpp"
#include "smt/error.hpp"


namespace sala::sym::exec
{

mem::Incomplete to_incomplete( const QueryFailure &failure )
{
    using Reason = mem::IncompleteKind;

    switch ( failure.kind )
    {
        case QueryFailureKind::Unknown:
            return { Reason::SolverUnknown, failure.reason };
        case QueryFailureKind::Timeout:
            return { Reason::SolverTimeout, failure.reason };
        case QueryFailureKind::Unsupported:
            return { Reason::Unsupported, failure.reason };
        case QueryFailureKind::Failure:
            return { Reason::SolverFailure, failure.reason };
    }

    UNREACHABLE();
}

template< typename T, typename Action >
static QueryResult< T > run_query( Action &&action )
{
    try
    {
        return action();
    }
    catch ( const smt::Unsupported &error )
    {
        return QueryFailure{ QueryFailureKind::Unsupported, error.what() };
    }
    catch ( const smt::BackendFailure &error )
    {
        return QueryFailure{ QueryFailureKind::Failure, error.what() };
    }
}

Queries::Queries( smt::SolverFactory &solvers )
    : _solvers( solvers )
    , _solver( solvers.create() )
{}

void Queries::check_expr( const Expr &expr ) const
{
    ASSERT( expr.valid(), "invalid query expression" );
    ASSERT( &expr.ctx() == &expr_ctx(),
        "query expression belongs to a different context" );
}

void Queries::reset( view< Expr > assumptions )
{
    for ( const auto &assumption : assumptions )
    {
        check_expr( assumption );
        ASSERT( assumption.is_bool(), "query assumption must be boolean" );
    }

    _solver.reset();
    for ( const auto &assumption : assumptions )
        _solver.add( assumption );
}

QueryFailure Queries::unknown() const
{
    auto reason = _solver.reason_unknown();
    const auto kind = reason == "timeout"
        ? QueryFailureKind::Timeout : QueryFailureKind::Unknown;

    return { kind, std::move( reason ) };
}

QueryResult< bool > Queries::may_be_true(
    const Expr &condition, view< Expr > assumptions )
{
    check_expr( condition );
    ASSERT( condition.is_bool(), "query condition must be boolean" );

    return run_query< bool >( [ & ]() -> QueryResult< bool >
    {
        reset( assumptions );
        _solver.add( condition );
        switch ( _solver.check() )
        {
            case smt::SolverStatus::SAT:     return true;
            case smt::SolverStatus::UNSAT:   return false;
            case smt::SolverStatus::UNKNOWN: return unknown();
        }

        UNREACHABLE();
    } );
}

QueryResult< bool > Queries::must_be_true(
    const Expr &condition, view< Expr > assumptions )
{
    check_expr( condition );
    ASSERT( condition.is_bool(), "query condition must be boolean" );

    return run_query< bool >( [ & ]() -> QueryResult< bool >
    {
        auto negation = expr_ctx().make( Expr::Op::Not, condition );
        auto result = may_be_true( negation, assumptions );
        if ( auto *answer = std::get_if< bool >( &result ) )
            *answer = !*answer;

        return result;
    } );
}

QueryResult< Expr > Queries::get_value(
    const Expr &value, view< Expr > assumptions )
{
    check_expr( value );

    return run_query< Expr >( [ & ]() -> QueryResult< Expr >
    {
        reset( assumptions );
        _solver.prepare_model_terms( view< Expr >( &value, 1 ) );
        switch ( _solver.check() )
        {
            case smt::SolverStatus::SAT:     return _solver.model().eval( value );
            case smt::SolverStatus::UNSAT:   return QueryUnsatisfiable{};
            case smt::SolverStatus::UNKNOWN: return unknown();
        }

        UNREACHABLE();
    } );
}

} // namespace sala::sym::exec
