#include "fixture/call_operands.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( call_operand_accumulation_has_linear_expression_copy_cost )
{
    const std::array argument_counts = { 0u, 1u, 16u, 256u, 1024u, 4096u };

    for_subtests( combinations( pointer_widths, argument_counts ),
        [ & ]( u32 bits, u64 arguments )
    {
        CallOperandsFixture f( bits, arguments );
        const auto before = f.faults.retains;
        auto outcomes = f.evaluator.step( f.state );
        const auto retains = f.faults.retains - before;

        // Allow constant overhead per operand, but not a copied growing prefix.
        SYMSALA_CHECK( retains <= 64 * arguments + 128 );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.front().state,
            .expected = &f.state,
        } );
        f.check_unhandled( f.state );
        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.eval.instructions,
            .expected = statistics_count( 1 ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
        f.check_call( outcomes.front() );

        f.state.mem = {};
        f.state.global_bindings.reset();
        f.check_call( outcomes.front() );
    } );
}

SYMSALA_TEST( call_operand_errors_preserve_prefix_and_successful_sibling_values )
{
    enum class Failure { Null, Uninitialized, Guarded };
    const std::array failures = { Failure::Null, Failure::Uninitialized, Failure::Guarded };
    const std::array positions = { 0u, 7u, 15u };

    for_subtests( combinations( pointer_widths, failures, positions ),
        [ & ]( u32 bits, Failure failure, u32 position )
    {
        CallOperandsFixture f( bits, 16 );
        const auto original = f.state.globals().constants.at( position );
        const auto valid = f.ctx.fresh( "valid", f.ctx.bool_sort() );
        if ( failure == Failure::Uninitialized )
            f.replace_address( position, f.allocate( f.bytes( position ) ) );
        else if ( failure == Failure::Null )
            f.replace_address( position, f.ctx.bv_zero( bits ) );
        else
        {
            f.replace_address( position,
                ite( valid, original, f.ctx.bv_zero( bits ) ) );
        }

        const auto outcomes = f.evaluator.step( f.state );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = failure == Failure::Guarded ? 2u : 1u,
        } );
        SYMSALA_CHECK( outcomes.front().is_error() );

        const auto &error = outcomes.front().error();
        SYMSALA_CHECK( error.error.is_fault() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.error.fault().kind,
            .expected = failure == Failure::Uninitialized
                ? mem::FaultKind::Uninitialized : mem::FaultKind::InvalidAccess,
        } );

        for ( const auto &outcome : outcomes )
            f.check_unhandled( *outcome.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.eval.instructions,
            .expected = statistics_count( 1 ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = failure == Failure::Guarded ? 2u : 1u,
        } );

        if ( failure == Failure::Guarded )
        {
            f.check_call( outcomes.back() );
            SYMSALA_CHECK_EQUAL( {
                .actual = outcomes.back().state,
                .expected = &f.state,
            } );
            SYMSALA_CHECK( outcomes.front().state != &f.state );

            const auto good = f.queries.must_be_true( valid,
                outcomes.back().state->path_cond.constraints() );
            SYMSALA_CHECK( good.has_value() );
            SYMSALA_CHECK( good.value() );

            const std::array assumptions{ error.guard };
            const auto bad = f.queries.must_be_true( !valid, assumptions );
            SYMSALA_CHECK( bad.has_value() );
            SYMSALA_CHECK( bad.value() );
        }
        else
        {
            SYMSALA_CHECK( error.guard.is_true() );
        }
    } );
}

SYMSALA_TEST( call_operand_infeasibility_produces_no_call_outcome )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        CallOperandsFixture f( bits, 16 );
        f.state.path_cond.add( f.ctx.FALSE );

        const auto outcomes = f.evaluator.step( f.state );
        SYMSALA_CHECK( outcomes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.status(),
            .expected = exec::State::Status::Infeasible,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.eval.instructions,
            .expected = statistics_count( 1 ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
