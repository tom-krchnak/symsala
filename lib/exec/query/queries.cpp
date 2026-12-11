#include "exec/query/queries.hpp"

#include "core/error.hpp"
#include "expr/context.hpp"
#include "smt/error.hpp"
#include "exec/query/range_facts.hpp"
#include "exec/path_cond.hpp"

#include <chrono>
#include <type_traits>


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

template< typename T >
static QueryOutcome query_outcome( const QueryResult< T > &result )
{
    if ( result.is_failure() )
    {
        switch ( result.failure().kind )
        {
            case QueryFailureKind::Unknown:     return QueryOutcome::Unknown;
            case QueryFailureKind::Timeout:     return QueryOutcome::Timeout;
            case QueryFailureKind::Unsupported: return QueryOutcome::Unsupported;
            case QueryFailureKind::Failure:     return QueryOutcome::Failure;
        }
    }

    if ( !result.has_value() )
        return QueryOutcome::Unsatisfiable;

    if constexpr ( std::is_same_v< T, bool > )
        return result.value() ? QueryOutcome::True : QueryOutcome::False;
    else
        return QueryOutcome::Values;
}

template< typename T, typename Action >
static QueryResult< T > measure_query( SolverStatistics &stats,
    QueryObserver *observer, QueryKind kind, view< Expr > terms,
    u64 assumptions, Action &&action )
{
    if constexpr ( !Statistics::enabled )
    {
        if ( !observer )
            return run_query< T >( std::forward< Action >( action ) );
    }

    const auto token = observer
        ? observer->query_started( kind, terms, assumptions )
        : QueryToken{};

    using clock = std::chrono::steady_clock;
    const auto start = clock::now();
    auto result = run_query< T >( std::forward< Action >( action ) );

    const auto elapsed = std::chrono::duration_cast< std::chrono::nanoseconds >(
        clock::now() - start ).count();

    if constexpr ( Statistics::enabled )
    {
        ++stats.queries;
        stats.time_ns += elapsed;

        if ( result.is_failure() )
        {
            switch ( result.failure().kind )
            {
                case QueryFailureKind::Unknown:     ++stats.unknown;     break;
                case QueryFailureKind::Timeout:     ++stats.timeouts;    break;
                case QueryFailureKind::Unsupported: ++stats.unsupported; break;
                case QueryFailureKind::Failure:     ++stats.failures;    break;
            }
        }
        else
        {
            bool sat = result.has_value();
            if constexpr ( std::is_same_v< T, bool > )
                sat = sat && result.value();

            if ( sat )
                ++stats.sat;
            else
                ++stats.unsat;
        }
    }

    if ( observer )
    {
        observer->query( { kind, query_outcome( result ), terms, assumptions,
            static_cast< u64 >( elapsed ), result.is_failure()
                ? std::string_view( result.failure().reason )
                : std::string_view{}, token } );
    }
    return result;
}

Queries::Queries( smt::SolverFactory &solvers, SolverStatistics &stats )
    : _solvers( solvers )
    , _solver( solvers.create() )
    , _stats( stats )
{}

void Queries::check_expr( const Expr &expr ) const
{
    ASSERT( expr.valid(), "invalid query expression" );
    ASSERT( &expr.ctx() == &expr_ctx(),
        "query expression belongs to a different context" );
}

void Queries::reset( view< Expr > assumptions, bool search )
{
    for ( const auto &assumption : assumptions )
    {
        check_expr( assumption );
        ASSERT( assumption.is_bool(), "query assumption must be boolean" );
    }

    _solver.reset();
    for ( const auto &assumption : assumptions )
    {
        _solver.add( search
            ? query_ranges::normalize_div_eq( assumption )
            : assumption );
    }

    if ( search )
    {
        for ( const auto &assumption : assumptions )
        {
            query_ranges::for_square_facts( assumption,
                [ & ]( const Expr &fact ) { _solver.add( fact ); } );
        }
    }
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

    return measure_query< bool >( _stats, _observer, QueryKind::MayBeTrue,
        view< Expr >( &condition, 1 ), assumptions.size(),
        [ & ]() -> QueryResult< bool >
    {
        reset( assumptions, true );
        _solver.add( query_ranges::normalize_div_eq( condition ) );
        query_ranges::for_square_facts( condition,
            [ & ]( const Expr &fact ) { _solver.add( fact ); } );

        switch ( _solver.check() )
        {
            case smt::SolverStatus::SAT:     return true;
            case smt::SolverStatus::UNSAT:   return false;
            case smt::SolverStatus::UNKNOWN: return unknown();
        }

        UNREACHABLE();
    } );
}

QueryResult< bool > Queries::may_be_true_on_path(
    const Expr &condition, const PathCond &path )
{
    check_expr( condition );
    ASSERT( condition.is_bool(), "query condition must be boolean" );
    ASSERT( !path._context || path._context == &expr_ctx(),
        "path belongs to a different context" );

    if ( condition.is_true() && path.known_feasible() )
        return true;

    auto result = may_be_true( condition, path.constraints() );
    if ( result.has_value() && result.value() )
        path._feasible = true;

    return result;
}

BranchQueries Queries::check_branch( const Expr &condition, const PathCond &path )
{
    check_expr( condition );
    ASSERT( condition.is_bool(), "branch condition must be boolean" );
    ASSERT( !path._context || path._context == &expr_ctx(),
        "path belongs to a different context" );

    BranchQueries arms
    {
        BranchQuery{ ( !condition ).simplify() },
        BranchQuery{ condition }
    };

    if ( path.known_feasible() )
    {
        if ( const auto known = path.known_truth( arms[ 0 ].guard ) )
        {
            arms[ 0 ].result = *known;
            arms[ 1 ].result = !*known;
            return arms;
        }
    }

    bool reuse_prefix = false;
    for ( auto &arm : arms )
    {
        if ( arm.guard.is_false() )
            continue;

        arm.result = check_branch_arm( arm.guard, path, reuse_prefix );
        reuse_prefix = arm.result.has_value();

        const bool infer_complement = &arm == &arms[ 0 ]
            && arm.result.has_value() && !arm.result.value() && path.known_feasible();
        if ( infer_complement )
        {
            arms[ 1 ].result = true;
            break;
        }
    }

    return arms;
}

QueryResult< bool > Queries::check_branch_arm( const Expr &condition,
    const PathCond &path, bool reuse_prefix )
{
    if ( !_solver.supports_assumptions() )
        return may_be_true_on_path( condition, path );

    check_expr( condition );
    ASSERT( condition.is_bool() );
    ASSERT( !path._context || path._context == &expr_ctx() );
    auto result = measure_query< bool >( _stats, _observer, QueryKind::BranchArm,
        view< Expr >( &condition, 1 ), path.constraints().size(),
        [ & ]() -> QueryResult< bool >
    {
        if ( !reuse_prefix )
            reset( path.constraints(), true );
        auto assertion = query_ranges::normalize_div_eq( condition );
        query_ranges::for_square_facts( condition,
            [ & ]( const Expr &fact ) { assertion = assertion && fact; } );
        switch ( _solver.check_assuming( assertion ) )
        {
            case smt::SolverStatus::SAT: return true;
            case smt::SolverStatus::UNSAT: return false;
            case smt::SolverStatus::UNKNOWN: return unknown();
        }
        UNREACHABLE();
    } );
    if ( result.has_value() && result.value() )
        path._feasible = true;
    return result;
}

QueryResult< bool > Queries::must_be_true(
    const Expr &condition, view< Expr > assumptions )
{
    check_expr( condition );
    ASSERT( condition.is_bool(), "query condition must be boolean" );

    return run_query< bool >( [ & ]() -> QueryResult< bool >
    {
        auto negation = !condition;
        auto result = may_be_true( negation, assumptions );
        if ( result.has_value() )
            result.value() = !result.value();

        return result;
    } );
}

QueryResult< Expr > Queries::get_value(
    const Expr &value, view< Expr > assumptions )
{
    check_expr( value );

    return measure_query< Expr >( _stats, _observer, QueryKind::GetValue,
        view< Expr >( &value, 1 ), assumptions.size(),
        [ & ]() -> QueryResult< Expr >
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

QueryResult< std::vector< Expr > > Queries::get_values(
    view< Expr > values, view< Expr > assumptions )
{
    for ( const auto &value : values )
        check_expr( value );

    return measure_query< std::vector< Expr > >( _stats, _observer,
        QueryKind::GetValues, values, assumptions.size(),
        [ & ]() -> QueryResult< std::vector< Expr > >
    {
        reset( assumptions );
        _solver.prepare_model_terms( values );

        switch ( _solver.check() )
        {
            case smt::SolverStatus::SAT:
            {
                std::vector< Expr > result;
                result.reserve( values.size() );

                auto model = _solver.model();
                for ( const auto &value : values )
                    result.push_back( model.eval( value ) );

                return result;
            }
            case smt::SolverStatus::UNSAT: return QueryUnsatisfiable{};
            case smt::SolverStatus::UNKNOWN: return unknown();
        }

        UNREACHABLE();
    } );
}

} // namespace sala::sym::exec
