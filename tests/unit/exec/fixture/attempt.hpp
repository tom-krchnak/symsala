#pragma once

#include "exec/attempt.hpp"
#include "framework.hpp"
#include "output/session.hpp"

#include <exception>
#include <new>
#include <stdexcept>
#include <string>


namespace sala::sym::test
{

enum class AttemptFailure
{
    Unsupported,
    SmtUnsupported,
    BackendFailure,
    CoreError,
    Assertion,
    ExecutionError,
    StandardError,
    Allocation,
    Output,
    Nonstandard,
};

struct AttemptCase
{
    const char *name;
    AttemptFailure failure;
    mem::IncompleteKind expected;
};

inline constexpr AttemptCase mapped_attempt_failures[] =
{
    { "unsupported", AttemptFailure::Unsupported,
        mem::IncompleteKind::Unsupported },
    { "SMT unsupported", AttemptFailure::SmtUnsupported,
        mem::IncompleteKind::Unsupported },
    { "backend failure", AttemptFailure::BackendFailure,
        mem::IncompleteKind::SolverFailure },
};

inline std::exception_ptr attempt_exception( AttemptFailure failure )
{
    switch ( failure )
    {
        case AttemptFailure::Unsupported:
        {
            return std::make_exception_ptr( UNSUPPORTED( "attempt failure" ) );
        }
        case AttemptFailure::SmtUnsupported:
        {
            return std::make_exception_ptr(
                smt::Unsupported( "attempt failure" ) );
        }
        case AttemptFailure::BackendFailure:
        {
            return std::make_exception_ptr(
                smt::BackendFailure( "attempt failure" ) );
        }
        case AttemptFailure::CoreError:
        {
            return std::make_exception_ptr( ERROR( "attempt failure" ) );
        }
        case AttemptFailure::Assertion:
        {
            return std::make_exception_ptr(
                exc::Assert( exc::loc::current(), "attempt failure" ) );
        }
        case AttemptFailure::ExecutionError:
        {
            return std::make_exception_ptr( EXEC_ERROR( "attempt failure" ) );
        }
        case AttemptFailure::StandardError:
        {
            return std::make_exception_ptr(
                std::runtime_error( "attempt failure" ) );
        }
        case AttemptFailure::Allocation:
        {
            return std::make_exception_ptr( std::bad_alloc{} );
        }
        case AttemptFailure::Output:
        {
            return std::make_exception_ptr(
                output::Failure( exc::loc::current(), "attempt failure" ) );
        }
        case AttemptFailure::Nonstandard:
        {
            return std::make_exception_ptr( u32{ 17 } );
        }
    }

    UNREACHABLE();
}

inline std::string attempt_message( std::exception_ptr failure )
{
    try
    {
        std::rethrow_exception( failure );
    }
    catch ( const std::exception &error )
    {
        return error.what();
    }
}

struct AttemptFixture
{
    Expr::Context &context( u32 index )
    {
        return index == 0 ? first.terms() : second.terms();
    }

    void emit( exec::eval::GuardedError error )
    {
        ++emissions;
        errors.push_back( std::move( error ) );
    }

    void check_error( Expr::Context &ctx,
        mem::IncompleteKind kind, const std::string &reason ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = errors.size(),
            .expected = 1u
        } );
        const auto &error = errors.front();
        SYMSALA_CHECK( error.error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.error.incomplete().kind,
            .expected = kind
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.error.reason(),
            .expected = reason
        } );
        SYMSALA_CHECK( error.guard.valid() );
        SYMSALA_CHECK( error.guard.is_bool() );
        SYMSALA_CHECK( error.guard.is_true() );
        SYMSALA_CHECK_EQUAL( {
            .actual = &error.guard.ctx(),
            .expected = &ctx
        } );
    }

    smt::Context first{ smt::ProviderKind::Z3 };
    smt::Context second{ smt::ProviderKind::Z3 };
    u32 actions = 0;
    u32 emissions = 0;
    std::vector< exec::eval::GuardedError > errors;
};

} // namespace sala::sym::test
