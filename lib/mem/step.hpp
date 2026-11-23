#pragma once

#include "core/error.hpp"
#include "core/types.hpp"
#include "expr/expr.hpp"

#include <string>
#include <utility>
#include <variant>
#include <vector>


namespace sala::sym::mem
{

enum class FaultKind
{
    InvalidAccess,
    OutOfBounds,
    Uninitialized,
    InvalidFree,
    UseAfterLifetime,
    PermissionDenied,
    Misaligned,
    OverlappingCopy,
};

struct Fault
{
    FaultKind kind;
    std::string reason;
};

enum class IncompleteReason
{
    Unsupported,
    EnumerationLimit,
    SolverUnknown,
    SolverTimeout,
    SolverFailure,
    ResourceLimit,
};

struct Incomplete
{
    IncompleteReason kind;
    std::string reason;
};

enum class Precision
{
    Exact,
    UnderApproximation,
    OverApproximation,
    MixedOrUnknown
};

struct PrecisionEffect
{
    Precision kind = Precision::Exact;
    std::string reason;

    opt< Expr > restriction;
    opt< Expr > unhandled;
};

template< typename State, typename T >
struct Success
{
    State state;
    T value;
};

template< typename State, typename T >
struct Outcome
{
    using Result = std::variant< Success< State, T >, Fault, Incomplete >;

    Expr guard;
    Result result;
};

template< typename State, typename T >
struct Step
{
    using Outcome = mem::Outcome< State, T >;

    explicit Step( Outcome outcome )
        : first( std::move( outcome ) )
    {}

    static Step success( Expr guard, State state, T value )
    {
        return Step{ Outcome{ std::move( guard ),
            Success< State, T >{ std::move( state ), std::move( value ) } } };
    }

    static Step failure( Expr guard, Fault fault )
    {
        return Step{ Outcome{ std::move( guard ), std::move( fault ) } };
    }

    static Step failure( Expr guard, Incomplete incomplete )
    {
        return Step{ Outcome{ std::move( guard ), std::move( incomplete ) } };
    }

    void add_success( Expr guard, State state, T value )
    {
        add( Outcome{ std::move( guard ), Success< State, T >{
            std::move( state ), std::move( value ) } } );
    }

    void add( Outcome outcome )
    {
        alternatives.push_back( std::move( outcome ) );
    }

    [[nodiscard]] u64 size() const
    {
        return 1 + alternatives.size();
    }

    Outcome &operator[]( u64 i )
    {
        ASSERT( i < size(), "memory step index is out of bounds" );
        return i == 0 ? first : alternatives[ i - 1 ];
    }

    const Outcome &operator[]( u64 i ) const
    {
        ASSERT( i < size(), "memory step index is out of bounds" );
        return i == 0 ? first : alternatives[ i - 1 ];
    }

    Outcome first;
    std::vector< Outcome > alternatives;

    PrecisionEffect precision;
};

struct ErrorResult
{
    static mem::Fault InvalidAccess( std::string reason )
    {
        return mem::Fault{ FaultKind::InvalidAccess, std::move( reason ) };
    }

    static mem::Fault OutOfBounds( std::string reason )
    {
        return mem::Fault{ FaultKind::OutOfBounds, std::move( reason ) };
    }

    static mem::Fault Uninitialized( std::string reason )
    {
        return mem::Fault{ FaultKind::Uninitialized, std::move( reason ) };
    }

    static mem::Fault InvalidFree( std::string reason )
    {
        return mem::Fault{ FaultKind::InvalidFree, std::move( reason ) };
    }

    static mem::Fault UseAfterLifetime( std::string reason )
    {
        return mem::Fault{ FaultKind::UseAfterLifetime, std::move( reason ) };
    }

    static mem::Fault PermissionDenied( std::string reason )
    {
        return mem::Fault{ FaultKind::PermissionDenied, std::move( reason ) };
    }

    static mem::Fault Misaligned( std::string reason )
    {
        return mem::Fault{ FaultKind::Misaligned, std::move( reason ) };
    }

    static mem::Fault OverlappingCopy( std::string reason )
    {
        return mem::Fault{ FaultKind::OverlappingCopy, std::move( reason ) };
    }

    static mem::Incomplete Incomplete( std::string reason )
    {
        return mem::Incomplete{ IncompleteReason::Unsupported, std::move( reason ) };
    }

    static mem::Incomplete EnumerationLimit( std::string reason )
    {
        return mem::Incomplete{ IncompleteReason::EnumerationLimit, std::move( reason ) };
    }

    static mem::Incomplete SolverUnknown( std::string reason )
    {
        return mem::Incomplete{ IncompleteReason::SolverUnknown, std::move( reason ) };
    }

    static mem::Incomplete SolverTimeout( std::string reason )
    {
        return mem::Incomplete{ IncompleteReason::SolverTimeout, std::move( reason ) };
    }

    static mem::Incomplete SolverFailure( std::string reason )
    {
        return mem::Incomplete{ IncompleteReason::SolverFailure, std::move( reason ) };
    }

    static mem::Incomplete ResourceLimit( std::string reason )
    {
        return mem::Incomplete{ IncompleteReason::ResourceLimit, std::move( reason ) };
    }
};

template< typename Step >
struct ErrorResultStep
{
    static Step Failure( Expr guard, mem::Fault fault )
    {
        return Step::failure( std::move( guard ), std::move( fault ) );
    }

    static Step Failure( Expr guard, mem::Incomplete incomplete )
    {
        return Step::failure( std::move( guard ), std::move( incomplete ) );
    }

    static Step InvalidAccess( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::InvalidAccess( std::move( reason ) ) );
    }

    static Step OutOfBounds( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::OutOfBounds( std::move( reason ) ) );
    }

    static Step Uninitialized( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::Uninitialized( std::move( reason ) ) );
    }

    static Step InvalidFree( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::InvalidFree( std::move( reason ) ) );
    }

    static Step UseAfterLifetime( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::UseAfterLifetime( std::move( reason ) ) );
    }

    static Step PermissionDenied( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::PermissionDenied( std::move( reason ) ) );
    }

    static Step Misaligned( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::Misaligned( std::move( reason ) ) );
    }

    static Step OverlappingCopy( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::OverlappingCopy( std::move( reason ) ) );
    }

    static Step Incomplete( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::Incomplete( std::move( reason ) ) );
    }

    static Step EnumerationLimit( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::EnumerationLimit( std::move( reason ) ) );
    }

    static Step SolverUnknown( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::SolverUnknown( std::move( reason ) ) );
    }

    static Step SolverTimeout( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::SolverTimeout( std::move( reason ) ) );
    }

    static Step SolverFailure( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::SolverFailure( std::move( reason ) ) );
    }

    static Step ResourceLimit( Expr guard, std::string reason )
    {
        return Failure( std::move( guard ), ErrorResult::ResourceLimit( std::move( reason ) ) );
    }
};

} // namespace sala::sym::mem
