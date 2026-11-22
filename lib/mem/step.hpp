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

    static Step fault( Expr guard,
        FaultKind kind, std::string reason )
    {
        return Step{ Outcome{ std::move( guard ),
            Fault{ kind, std::move( reason ) } } };
    }

    static Step incomplete( Expr guard,
        IncompleteReason kind, std::string reason )
    {
        return Step{ Outcome{ std::move( guard ),
            Incomplete{ kind, std::move( reason ) } } };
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

} // namespace sala::sym
