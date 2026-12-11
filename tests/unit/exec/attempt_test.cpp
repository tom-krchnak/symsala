#include "exec/fixture/attempt.hpp"
#include "exec/fixture/executor.hpp"
#include "fixture/combinations.hpp"
#include "utils/string.hpp"

#include <array>


namespace sala::sym::test
{

inline constexpr std::array attempt_contexts = { 0u, 1u };

SYMSALA_TEST( execution_attempt_success_does_not_emit_an_error )
{
    for_subtests( combinations( attempt_contexts ),
        [ & ]( u32 index )
    {
        AttemptFixture f;
        exec::attempt_execution( f.context( index ),
            [ & ]() { ++f.actions; return 17; },
            [ & ]( exec::eval::GuardedError error )
                { f.emit( std::move( error ) ); } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.actions,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.emissions,
            .expected = 0u
        } );
        SYMSALA_CHECK( f.errors.empty() );
    } );
}

SYMSALA_TEST( execution_attempt_translates_only_the_three_recoverable_families )
{
    for_subtests( combinations( attempt_contexts, mapped_attempt_failures ),
        [ & ]( u32 index, const AttemptCase &test )
    {
        AttemptFixture f;
        auto source = attempt_exception( test.failure );
        const auto reason = attempt_message( source );
        auto &ctx = f.context( index );

        exec::attempt_execution( ctx,
            [ & ]() { ++f.actions; std::rethrow_exception( source ); },
            [ & ]( exec::eval::GuardedError error )
                { f.emit( std::move( error ) ); } );

        source = {};

        SYMSALA_CHECK_EQUAL( {
            .actual = f.actions,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.emissions,
            .expected = 1u
        } );
        f.check_error( ctx, test.expected, reason );
    } );
}

SYMSALA_TEST( execution_attempt_propagates_unrecognized_exceptions_unchanged )
{
    const std::array failures =
    {
        AttemptFailure::CoreError,
        AttemptFailure::Assertion,
        AttemptFailure::ExecutionError,
        AttemptFailure::StandardError,
        AttemptFailure::Allocation,
        AttemptFailure::Output,
        AttemptFailure::Nonstandard
    };

    for_subtests( combinations( attempt_contexts, failures ),
        [ & ]( u32 index, AttemptFailure failure )
    {
        AttemptFixture f;
        const auto source = attempt_exception( failure );
        std::exception_ptr caught;

        try
        {
            exec::attempt_execution( f.context( index ),
                [ & ]() { ++f.actions; std::rethrow_exception( source ); },
                [ & ]( exec::eval::GuardedError error )
                    { f.emit( std::move( error ) ); } );
        }
        catch ( ... )
        {
            caught = std::current_exception();
        }

        SYMSALA_CHECK( caught == source );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.actions,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.emissions,
            .expected = 0u
        } );
        SYMSALA_CHECK( f.errors.empty() );
    } );
}

SYMSALA_TEST( execution_attempt_does_not_retranslate_errors_thrown_by_its_sink )
{
    const std::array sink_failures =
    {
        AttemptFailure::Unsupported,
        AttemptFailure::SmtUnsupported,
        AttemptFailure::BackendFailure,
        AttemptFailure::Output,
        AttemptFailure::Allocation,
        AttemptFailure::Nonstandard
    };

    for_subtests( combinations( attempt_contexts, sink_failures ),
        [ & ]( u32 index, AttemptFailure failure )
    {
        AttemptFixture f;
        const auto source = attempt_exception( AttemptFailure::Unsupported );
        const auto sink_error = attempt_exception( failure );
        const auto reason = attempt_message( source );
        auto &ctx = f.context( index );
        std::exception_ptr caught;

        try
        {
            exec::attempt_execution( ctx,
                [ & ]() { ++f.actions; std::rethrow_exception( source ); },
                [ & ]( exec::eval::GuardedError error )
                {
                    f.emit( std::move( error ) );
                    std::rethrow_exception( sink_error );
                } );
        }
        catch ( ... )
        {
            caught = std::current_exception();
        }

        SYMSALA_CHECK( caught == sink_error );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.actions,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.emissions,
            .expected = 1u
        } );
        f.check_error( ctx, mem::IncompleteKind::Unsupported, reason );
    } );
}

SYMSALA_TEST( execution_attempt_accepts_move_only_actions_and_sinks )
{
    const std::array failure_modes = { false, true };

    for_subtests( combinations( attempt_contexts, failure_modes ),
        [ & ]( u32 index, bool fail )
    {
        AttemptFixture f;
        const auto source = attempt_exception( AttemptFailure::Unsupported );
        const auto reason = attempt_message( source );
        auto &ctx = f.context( index );

        auto action = [ token = make_ptr< u32 >( 17 ), &f, fail, source ]
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = *token,
                .expected = 17u
            } );

            ++f.actions;
            if ( fail )
                std::rethrow_exception( source );
        };
        auto sink = [ token = make_ptr< u32 >( 19 ), &f ]
            ( exec::eval::GuardedError error )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = *token,
                .expected = 19u
            } );
            f.emit( std::move( error ) );
        };

        exec::attempt_execution( ctx, std::move( action ), std::move( sink ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.actions,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.emissions,
            .expected = fail ? 1u : 0u
        } );
        if ( fail )
            f.check_error( ctx, mem::IncompleteKind::Unsupported, reason );
        else
            SYMSALA_CHECK( f.errors.empty() );
    } );
}

SYMSALA_TEST( nested_execution_attempts_keep_the_inner_recovery_boundary )
{
    for_subtests( combinations( attempt_contexts, mapped_attempt_failures ),
        [ & ]( u32 index, const AttemptCase &test )
    {
        AttemptFixture f;
        const auto source = attempt_exception( test.failure );
        const auto reason = attempt_message( source );
        auto &inner = f.context( index );
        auto &outer = f.context( 1 - index );

        exec::attempt_execution( outer,
            [ & ]()
            {
                ++f.actions;
                exec::attempt_execution( inner,
                    [ & ]() { ++f.actions; std::rethrow_exception( source ); },
                    [ & ]( exec::eval::GuardedError error )
                        { f.emit( std::move( error ) ); } );
            },
            [ & ]( exec::eval::GuardedError error )
                { f.emit( std::move( error ) ); } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.actions,
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.emissions,
            .expected = 1u
        } );
        f.check_error( inner, test.expected, reason );
    } );
}

SYMSALA_TEST( initialization_failures_keep_their_distinct_rethrow_policies )
{
    const std::array memory_failures = { false, true };

    for_subtests( combinations( pointer_widths, memory_failures ),
        [ & ]( u32 bits, bool memory_failure )
    {
        ExecutorFixture f( bits );
        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );
        f.global( 1 );
        if ( memory_failure )
            f.global( f.config.layout.max() );
        else
        {
            const auto initializer = sala::Program::static_initializer_name();
            const auto init = f.function( initializer, {}, { 4 } );
            f.emit( init, 0, Opcode::RET );
        }

        std::string message;
        try
        {
            ( void ) f.run();
        }
        catch ( const exc::ExecError &error )
        {
            message = error.what();
        }

        SYMSALA_CHECK( !message.empty() );
        f.check_incomplete( {
            .expected = memory_failure
                ? mem::IncompleteKind::ResourceLimit
                : mem::IncompleteKind::Unsupported
        } );
        SYMSALA_CHECK( util::contains( message,
            memory_failure ? "memory setup: " : "program initialization: " ) );
        SYMSALA_CHECK( !util::contains( message,
            memory_failure ? "program initialization: " : "memory setup: " ) );
        SYMSALA_CHECK( util::contains( message, f.failure< mem::Incomplete >().reason ) );
        SYMSALA_CHECK( f.state().terminal->guard.is_true() );
        SYMSALA_CHECK( !f.state().terminal->location.has_value() );
        SYMSALA_CHECK( f.state().frames.empty() );
    } );
}

} // namespace sala::sym::test
