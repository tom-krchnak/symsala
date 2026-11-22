#pragma once

#include "mem/step.hpp"


namespace sala::sym::mem::ops
{

template< typename Step >
struct Result
{
    Step Failure( Expr guard, mem::Fault fault ) const
    {
        return Step::failure( std::move( guard ), std::move( fault ) );
    }

    Step Failure( Expr guard, mem::Incomplete incomplete ) const
    {
        return Step::failure( std::move( guard ), std::move( incomplete ) );
    }

    Step InvalidAccess( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), InvalidAccess( std::move( reason ) ) );
    }

    mem::Fault InvalidAccess( std::string reason ) const
    {
        return mem::Fault{ FaultKind::InvalidAccess, std::move( reason ) };
    }

    Step OutOfBounds( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), OutOfBounds( std::move( reason ) ) );
    }

    mem::Fault OutOfBounds( std::string reason ) const
    {
        return mem::Fault{ FaultKind::OutOfBounds, std::move( reason ) };
    }

    Step Uninitialized( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), Uninitialized( std::move( reason ) ) );
    }

    mem::Fault Uninitialized( std::string reason ) const
    {
        return mem::Fault{ FaultKind::Uninitialized, std::move( reason ) };
    }

    Step InvalidFree( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), InvalidFree( std::move( reason ) ) );
    }

    mem::Fault InvalidFree( std::string reason ) const
    {
        return mem::Fault{ FaultKind::InvalidFree, std::move( reason ) };
    }

    Step UseAfterLifetime( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), UseAfterLifetime( std::move( reason ) ) );
    }

    mem::Fault UseAfterLifetime( std::string reason ) const
    {
        return mem::Fault{ FaultKind::UseAfterLifetime, std::move( reason ) };
    }

    Step PermissionDenied( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), PermissionDenied( std::move( reason ) ) );
    }

    mem::Fault PermissionDenied( std::string reason ) const
    {
        return mem::Fault{ FaultKind::PermissionDenied, std::move( reason ) };
    }

    Step Misaligned( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), Misaligned( std::move( reason ) ) );
    }

    mem::Fault Misaligned( std::string reason ) const
    {
        return mem::Fault{ FaultKind::Misaligned, std::move( reason ) };
    }

    Step OverlappingCopy( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), OverlappingCopy( std::move( reason ) ) );
    }

    mem::Fault OverlappingCopy( std::string reason ) const
    {
        return mem::Fault{ FaultKind::OverlappingCopy, std::move( reason ) };
    }

    Step Incomplete( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), Incomplete( std::move( reason ) ) );
    }

    mem::Incomplete Incomplete( std::string reason ) const
    {
        return mem::Incomplete{ IncompleteReason::Unsupported, std::move( reason ) };
    }

    Step EnumerationLimit( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), EnumerationLimit( std::move( reason ) ) );
    }

    mem::Incomplete EnumerationLimit( std::string reason ) const
    {
        return mem::Incomplete{ IncompleteReason::EnumerationLimit, std::move( reason ) };
    }

    Step SolverUnknown( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), SolverUnknown( std::move( reason ) ) );
    }

    mem::Incomplete SolverUnknown( std::string reason ) const
    {
        return mem::Incomplete{ IncompleteReason::SolverUnknown, std::move( reason ) };
    }

    Step SolverTimeout( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), SolverTimeout( std::move( reason ) ) );
    }

    mem::Incomplete SolverTimeout( std::string reason ) const
    {
        return mem::Incomplete{ IncompleteReason::SolverTimeout, std::move( reason ) };
    }

    Step SolverFailure( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), SolverFailure( std::move( reason ) ) );
    }

    mem::Incomplete SolverFailure( std::string reason ) const
    {
        return mem::Incomplete{ IncompleteReason::SolverFailure, std::move( reason ) };
    }

    Step ResourceLimit( Expr guard, std::string reason ) const
    {
        return Failure( std::move( guard ), ResourceLimit( std::move( reason ) ) );
    }

    mem::Incomplete ResourceLimit( std::string reason ) const
    {
        return mem::Incomplete{ IncompleteReason::ResourceLimit, std::move( reason ) };
    }
};

} // namespace sala::sym::mem::ops
