#include "fixture/external_step.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( external_steps_return_continuations_without_applying_executor_policy )
{
    using Case = ExternalStepCase;
    const std::array cases = { Case::Length, Case::Comparison, Case::CopyRead,
        Case::CopyCheck, Case::CopyWrite, Case::Format, Case::OutputString, Case::Puts };

    for_subtests( combinations( pointer_widths, cases ),
        [ & ]( u32 bits, Case which )
    {
        ExternalStepFixture f( bits );
        f.start( which );
        auto &sibling = f.states.fork( *f.state );

        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state,
            .expected = f.state,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Continue >( arms[ 0 ].result ) );
        f.check_unhandled( *f.state );
        SYMSALA_CHECK( f.state->external.has_value() );
        SYMSALA_CHECK( sibling.external.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = sibling.external->offset(),
            .expected = 0u,
        } );

        if ( which == Case::CopyCheck )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state->external->copy_scan().phase,
                .expected = exec::CopyPhase::Write,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = sibling.external->copy_scan().phase,
                .expected = exec::CopyPhase::Check,
            } );
        }
        else if ( which == Case::Puts || which == Case::OutputString )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state->external->print_scan().string_offset,
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = sibling.external->print_scan().string_offset,
                .expected = 0u,
            } );
        }
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state->external->offset(),
                .expected = 1u,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( *f.state, f.target, 1 ).numeral_u64(),
            .expected = which == Case::CopyWrite ? u64( 'a' ) : 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( sibling, f.target, 1 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( external_completion_resets_only_the_successful_continuation )
{
    using Case = ExternalStepCase;
    const std::array cases = { Case::Length, Case::Comparison,
        Case::CopyWrite, Case::Format, Case::Puts };

    for_subtests( combinations( pointer_widths, cases ),
        [ & ]( u32 bits, Case which )
    {
        ExternalStepFixture f( bits );
        f.start( which );
        if ( which == Case::Comparison )
            f.state->external->string_scan().length = f.pointer( 0 );
        else if ( which == Case::CopyWrite )
            f.state->external->copy_scan().offset = 2;
        else if ( which == Case::Puts )
            f.state->external->print_scan().string_offset = 1;
        else
            f.state->external->offset() = 1;

        auto &sibling = f.states.fork( *f.state );
        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Advance >( arms[ 0 ].result ) );
        f.check_unhandled( *f.state );
        SYMSALA_CHECK( !f.state->external.has_value() );
        SYMSALA_CHECK( sibling.external.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( sibling, f.destination, bits / 8 ).numeral_u64(),
            .expected = 17u,
        } );

        const auto bytes = which == Case::Length || which == Case::CopyWrite
            ? bits / 8 : 4u;
        const auto value = f.load( *f.state, f.destination, bytes );
        if ( which == Case::Puts )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state->inputs.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK( sibling.inputs.empty() );

            const auto nonnegative = f.queries.must_be_true(
                sge( value, f.ctx.bv_zero( 32 ) ), f.state->path_cond.constraints() );
            SYMSALA_CHECK( nonnegative.has_value() );
            SYMSALA_CHECK( nonnegative.value() );
        }
        else
        {
            const auto expected = which == Case::Length ? f.pointer( 1 )
                : which == Case::CopyWrite ? f.target : f.ctx.bv_zero( 32 );
            SYMSALA_CHECK_EQUAL( {
                .actual = value.numeral_u64(),
                .expected = expected.numeral_u64(),
            } );
            SYMSALA_CHECK( f.state->inputs.empty() );
        }
    } );
}

SYMSALA_TEST( external_errors_are_guarded_outcomes_not_terminal_mutations )
{
    enum class Error { Source, Uninitialized, Wrap, Overlap, Destination, Format };
    const std::array cases = { Error::Source, Error::Uninitialized, Error::Wrap,
        Error::Overlap, Error::Destination, Error::Format };

    for_subtests( combinations( pointer_widths, cases ),
        [ & ]( u32 bits, Error which )
    {
        ExternalStepFixture f( bits );
        f.start( which == Error::Overlap ? ExternalStepCase::CopyCheck
            : which == Error::Format ? ExternalStepCase::Format : ExternalStepCase::Length );
        auto expected = mem::FaultKind::InvalidAccess;
        if ( which == Error::Source )
            f.state->external->string_scan().left = f.pointer( 0 );
        else if ( which == Error::Uninitialized )
        {
            f.state->external->string_scan().left = f.allocate(
                2, mem::InitialContents::Uninitialized );
            expected = mem::FaultKind::Uninitialized;
        }
        else if ( which == Error::Wrap )
        {
            f.state->external->string_scan().left = f.pointer( f.config.layout.max() );
            f.state->external->offset() = 1;
            expected = mem::FaultKind::OutOfBounds;
        }
        else if ( which == Error::Overlap )
        {
            f.state->external->copy_scan().target = f.source;
            expected = mem::FaultKind::OverlappingCopy;
        }
        else if ( which == Error::Destination )
        {
            f.state->external->string_scan().destination = f.pointer( 0 );
            f.state->external->offset() = 1;
        }
        else
        {
            f.store( *f.state, f.source, 1, f.ctx.bv_val( 'q', 8 ) );
            f.state->external->print_scan().phase = exec::PrintPhase::Conversion;
        }

        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( arms[ 0 ].is_error() );
        const auto &error = arms[ 0 ].error();
        SYMSALA_CHECK( error.guard.is_true() );
        if ( which == Error::Format )
        {
            SYMSALA_CHECK( error.error.is_incomplete() );
            SYMSALA_CHECK_EQUAL( {
                .actual = error.error.incomplete().kind,
                .expected = mem::IncompleteKind::Unsupported,
            } );
        }
        else
        {
            SYMSALA_CHECK( error.error.is_fault() );
            SYMSALA_CHECK_EQUAL( {
                .actual = error.error.fault().kind,
                .expected = expected,
            } );
        }
        f.check_unhandled( *f.state );
        SYMSALA_CHECK( f.state->external.has_value() );
    } );
}

SYMSALA_TEST( external_symbolic_terminators_preserve_outcome_order_and_fork_history )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        ExternalStepFixture f( bits );
        const auto stop = f.ctx.fresh( "stop", f.ctx.bool_sort() );
        f.store( *f.state, f.source, 1,
            ite( stop, f.ctx.bv_zero( 8 ), f.ctx.bv_val( 'a', 8 ) ) );
        f.start( ExternalStepCase::Length );

        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Continue >( arms[ 0 ].result ) );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Advance >( arms[ 1 ].result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state,
            .expected = f.state,
        } );
        SYMSALA_CHECK( arms[ 1 ].state != f.state );
        f.check_unhandled( *arms[ 0 ].state );
        f.check_unhandled( *arms[ 1 ].state );
        SYMSALA_CHECK( arms[ 0 ].state->external.has_value() );
        SYMSALA_CHECK( !arms[ 1 ].state->external.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state->external->offset(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( *arms[ 0 ].state, f.destination, bits / 8 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( *arms[ 1 ].state, f.destination, bits / 8 ).numeral_u64(),
            .expected = 0u,
        } );

        const auto stopped = f.queries.must_be_true( stop,
            arms[ 1 ].state->path_cond.constraints() );
        SYMSALA_CHECK( stopped.has_value() );
        SYMSALA_CHECK( stopped.value() );
    } );
}

SYMSALA_TEST( external_branch_failures_preserve_the_other_arm )
{
    const std::array assumption_modes = { false, true };
    const std::array failed_arms = { 0u, 1u };
    const std::array stages = { QueryStage::PrepareCheck, QueryStage::Check,
        QueryStage::FinishCheck };
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( pointer_widths, assumption_modes, failed_arms, stages, kinds ),
        [ & ]( u32 bits, bool assumptions, u32 failed, QueryStage stage, auto kind )
    {
        ExternalStepFixture f( bits );
        f.faults.assumptions = assumptions;
        f.store( *f.state, f.source, 1, ite( f.ctx.fresh( "stop", f.ctx.bool_sort() ),
            f.ctx.bv_zero( 8 ), f.ctx.bv_val( 'a', 8 ) ) );
        f.start( ExternalStepCase::Length );
        f.faults.stage = stage;
        f.faults.kind = kind;
        f.faults.skip = failed;

        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( arms[ failed ].is_error() );

        const auto &error = arms[ failed ].error().error;
        SYMSALA_CHECK( error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.incomplete().kind,
            .expected = kind == exec::QueryFailureKind::Unsupported
                ? mem::IncompleteKind::Unsupported : mem::IncompleteKind::SolverFailure,
        } );
        SYMSALA_CHECK( !arms[ 1 - failed ].is_error() );
        if ( failed == 0 )
            SYMSALA_CHECK( std::holds_alternative< exec::eval::Advance >( arms[ 1 ].result ) );
        else
            SYMSALA_CHECK( std::holds_alternative< exec::eval::Continue >( arms[ 0 ].result ) );
        f.check_unhandled( *arms[ 0 ].state );
        f.check_unhandled( *arms[ 1 ].state );
        f.check_recovered();
    } );
}

SYMSALA_TEST( external_late_arm_exceptions_do_not_discard_earlier_outcomes )
{
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, auto kind )
    {
        ExternalStepFixture f( bits );
        f.store( *f.state, f.source, 1, ite( f.ctx.fresh( "stop", f.ctx.bool_sort() ),
            f.ctx.bv_zero( 8 ), f.ctx.bv_val( 'a', 8 ) ) );
        f.start( ExternalStepCase::Comparison );
        f.state->external->string_scan().kind = exec::StringKind::Strcmp;
        bool injected = false;
        f.faults.before_stage = [ & ]( QueryStage stage )
        {
            if ( !injected && stage == QueryStage::Make && f.states.states().size() == 2
                && f.state->external->offset() == 1 )
            {
                injected = true;
                f.faults.stage = stage;
                f.faults.kind = kind;
            }
        };

        const auto arms = f.step();

        SYMSALA_CHECK( injected );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Continue >( arms[ 0 ].result ) );
        SYMSALA_CHECK( arms[ 1 ].is_error() );

        const auto &error = arms[ 1 ].error().error;
        SYMSALA_CHECK( error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.incomplete().kind,
            .expected = kind == exec::QueryFailureKind::Unsupported
                ? mem::IncompleteKind::Unsupported
                : mem::IncompleteKind::SolverFailure,
        } );
        f.check_unhandled( *arms[ 0 ].state );
        f.check_unhandled( *arms[ 1 ].state );
        SYMSALA_CHECK( arms[ 0 ].state->external.has_value() );
        SYMSALA_CHECK( arms[ 1 ].state->external.has_value() );
    } );
}

SYMSALA_TEST( external_unsupported_conversion_preserves_its_valid_sibling )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        ExternalStepFixture f( bits );
        f.store( *f.state, f.source, 1, ite( f.ctx.fresh( "conversion",
            f.ctx.bool_sort() ), f.ctx.bv_val( 'q', 8 ), f.ctx.bv_val( 'd', 8 ) ) );
        f.start( ExternalStepCase::Format );
        auto &print = f.state->external->print_scan();
        print.phase = exec::PrintPhase::Conversion;
        print.next_argument = 2;
        print.arguments[ 2 ] = f.ctx.bv_val( 7, 32 );

        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( arms[ 0 ].is_error() );
        SYMSALA_CHECK( arms[ 0 ].error().error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].error().error.incomplete().kind,
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Continue >( arms[ 1 ].result ) );
        f.check_unhandled( *arms[ 0 ].state );
        f.check_unhandled( *arms[ 1 ].state );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].state->external->offset(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 1 ].state->external->offset(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 1 ].state->external->print_scan().phase,
            .expected = exec::PrintPhase::Format,
        } );
    } );
}

SYMSALA_TEST( external_dispatch_exceptions_become_error_outcomes )
{
    const std::array kinds = { exec::QueryFailureKind::Unsupported,
        exec::QueryFailureKind::Failure };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, auto kind )
    {
        ExternalStepFixture f( bits );
        f.start( ExternalStepCase::Length );
        f.state->external->string_scan().left = f.ctx.fresh(
            "address", f.ctx.bv_sort( bits ) );
        f.faults.stage = QueryStage::Make;
        f.faults.kind = kind;

        const auto arms = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( arms[ 0 ].is_error() );

        const auto &error = arms[ 0 ].error();
        SYMSALA_CHECK( error.guard.is_true() );
        SYMSALA_CHECK( error.error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.error.incomplete().kind,
            .expected = kind == exec::QueryFailureKind::Unsupported
                ? mem::IncompleteKind::Unsupported
                : mem::IncompleteKind::SolverFailure,
        } );
        f.check_unhandled( *f.state );
        SYMSALA_CHECK( f.state->external.has_value() );
    } );
}

SYMSALA_TEST( external_infeasible_branches_return_no_successor )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        ExternalStepFixture f( bits );
        f.store( *f.state, f.source, 1, f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) ) );
        f.start( ExternalStepCase::Length );
        f.state->path_cond.add( f.ctx.FALSE );

        const auto arms = f.step();

        SYMSALA_CHECK( arms.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->status(),
            .expected = exec::State::Status::Infeasible,
        } );
        SYMSALA_CHECK( !f.state->terminal.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
