#pragma once

#include <string>
#include <utility>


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

} // namespace sala::sym::mem
