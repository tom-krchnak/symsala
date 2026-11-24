#pragma once

#include "core/error.hpp"
#include "core/types.hpp"
#include "mem/outcome.hpp"

#include <string>
#include <utility>
#include <vector>


namespace sala::sym::mem
{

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

    static Step invalid_access( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::InvalidAccess( std::move( reason ) ) );
    }

    static Step out_of_bounds( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::OutOfBounds( std::move( reason ) ) );
    }

    static Step uninitialized( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::Uninitialized( std::move( reason ) ) );
    }

    static Step invalid_free( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::InvalidFree( std::move( reason ) ) );
    }

    static Step use_after_lifetime( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::UseAfterLifetime( std::move( reason ) ) );
    }

    static Step permission_denied( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::PermissionDenied( std::move( reason ) ) );
    }

    static Step misaligned( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::Misaligned( std::move( reason ) ) );
    }

    static Step overlapping_copy( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::OverlappingCopy( std::move( reason ) ) );
    }

    static Step incomplete( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::Unsupported( std::move( reason ) ) );
    }

    static Step enumeration_limit( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::EnumerationLimit( std::move( reason ) ) );
    }

    static Step solver_unknown( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::SolverUnknown( std::move( reason ) ) );
    }

    static Step solver_timeout( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::SolverTimeout( std::move( reason ) ) );
    }

    static Step solver_failure( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::SolverFailure( std::move( reason ) ) );
    }

    static Step resource_limit( Expr guard, std::string reason )
    {
        return failure( std::move( guard ),
            mem::ResourceLimit( std::move( reason ) ) );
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

} // namespace sala::sym::mem
