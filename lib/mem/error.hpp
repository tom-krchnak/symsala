#pragma once

#include "core/error.hpp"

#include <string>
#include <utility>
#include <variant>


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

enum class IncompleteKind
{
    Unsupported,
    EnumerationLimit,
    SolverUnknown,
    SolverTimeout,
    SolverFailure,
    ResourceLimit,
};

struct Fault
{
    FaultKind kind;
    std::string reason;
};

struct Incomplete
{
    IncompleteKind kind;
    std::string reason;
};

struct Error
{
    Error( Fault fault )
        : _data( std::move( fault ) )
    {}

    Error( Incomplete incomplete )
        : _data( std::move( incomplete ) )
    {}

    [[nodiscard]] bool is_fault() const
    {
        return std::holds_alternative< Fault >( _data );
    }

    [[nodiscard]] bool is_incomplete() const
    {
        return std::holds_alternative< Incomplete >( _data );
    }

    const Fault &fault() const
    {
        ASSERT( is_fault(), "memory error is not a fault" );
        return std::get< Fault >( _data );
    }

    const Incomplete &incomplete() const
    {
        ASSERT( is_incomplete(), "memory error is not incomplete" );
        return std::get< Incomplete >( _data );
    }

    const std::string &reason() const
    {
        return is_fault() ? fault().reason : incomplete().reason;
    }

private:

    std::variant< Fault, Incomplete > _data;
};


inline Fault InvalidAccess( std::string reason )
{
    return { FaultKind::InvalidAccess, std::move( reason ) };
}

inline Fault OutOfBounds( std::string reason )
{
    return { FaultKind::OutOfBounds, std::move( reason ) };
}

inline Fault Uninitialized( std::string reason )
{
    return { FaultKind::Uninitialized, std::move( reason ) };
}

inline Fault InvalidFree( std::string reason )
{
    return { FaultKind::InvalidFree, std::move( reason ) };
}

inline Fault UseAfterLifetime( std::string reason )
{
    return { FaultKind::UseAfterLifetime, std::move( reason ) };
}

inline Fault PermissionDenied( std::string reason )
{
    return { FaultKind::PermissionDenied, std::move( reason ) };
}

inline Fault Misaligned( std::string reason )
{
    return { FaultKind::Misaligned, std::move( reason ) };
}

inline Fault OverlappingCopy( std::string reason )
{
    return { FaultKind::OverlappingCopy, std::move( reason ) };
}

inline Incomplete Unsupported( std::string reason )
{
    return { IncompleteKind::Unsupported, std::move( reason ) };
}

inline Incomplete EnumerationLimit( std::string reason )
{
    return { IncompleteKind::EnumerationLimit, std::move( reason ) };
}

inline Incomplete SolverUnknown( std::string reason )
{
    return { IncompleteKind::SolverUnknown, std::move( reason ) };
}

inline Incomplete SolverTimeout( std::string reason )
{
    return { IncompleteKind::SolverTimeout, std::move( reason ) };
}

inline Incomplete SolverFailure( std::string reason )
{
    return { IncompleteKind::SolverFailure, std::move( reason ) };
}

inline Incomplete ResourceLimit( std::string reason )
{
    return { IncompleteKind::ResourceLimit, std::move( reason ) };
}

} // namespace sala::sym::mem
