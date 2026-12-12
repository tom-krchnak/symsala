#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/evaluator.hpp"
#include "fixture/native.hpp"
#include "utils.hpp"

#include <limits>
#include <string>

namespace sala::sym::test
{

constexpr u64 max_value( u32 bits )
{
    return bits == 64
        ? std::numeric_limits< u64 >::max()
        : ( u64( 1 ) << bits ) - 1;
}

void check_binary_case( Opcode opcode, Modifier modifier, u64 lhs, u64 rhs,
    u32 bits, u64 expected, u32 result_bits = 0 )
{
    const auto name = concat( opcode, '_', modifier, '_', bits,
        "_lhs_", lhs, "_rhs_", rhs );

    subtest( name, [ = ]
    {
        const auto output_bits = result_bits
            ? result_bits
            : bits;

        EvaluatorFixture f{ { bits / 8, bits / 8, output_bits / 8 } };

        f.set_local( 0, lhs );
        f.set_local( 1, rhs );
        f.add_binary( opcode, 2, 0, 1, modifier );

        const auto actual = f.evaluate( 2 );

        SYMSALA_CHECK_EQUAL( {
            .actual = actual.width(),
            .expected = output_bits,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = actual,
            .expected = f.value( expected, output_bits ),
        } );
    } );
}

void check_rejected_binary_case( Opcode opcode, Modifier modifier,
    u64 lhs, u64 rhs, u32 bits )
{
    subtest( concat( "rejected_", opcode, '_', modifier, '_', bits,
        "_lhs_", lhs, "_rhs_", rhs ), [ = ]
    {
        EvaluatorFixture f{ { bits / 8, bits / 8, bits / 8 } };

        f.set_local( 0, lhs );
        f.set_local( 1, rhs );
        f.set_local( 2, 17 );
        f.add_binary( opcode, 2, 0, 1, modifier );

        f.evaluator->check_unsupported( *f.state );
        const auto unchanged = f.memory->load( *f.state,
            f.state->frame().locals().at( 2 ), bits / 8 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = unchanged,
            .expected = f.value( 17, bits ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

void check_comparison_case( Opcode opcode, Modifier modifier,
    u64 lhs, u64 rhs, u32 bits, bool expected )
{
    check_binary_case( opcode, modifier, lhs, rhs, bits, expected, 8 );
}

void check_constrained( EvaluatorFixture &f, const Expr &result,
    const Expr &constraint, const Expr &expected )
{
    f.solver.add( constraint );
    f.solver.add( result != expected );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.solver.check(),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

SYMSALA_TEST( integer_ops )
{
    for ( const auto bits : { 8u, 16u, 32u, 64u } )
    {
        const auto max = max_value( bits );
        const auto sign = u64( 1 ) << ( bits - 1 );
        const auto smax = sign - 1;

        check_binary_case( Opcode::ADD, u_mod, max, 1, bits, 0 );
        check_binary_case( Opcode::ADD, u_mod, sign, smax, bits, max );
        check_binary_case( Opcode::ADD, u_mod, 0, 1, bits, 1 );

        check_binary_case( Opcode::SUB, u_mod, 0, 1, bits, max );
        check_binary_case( Opcode::SUB, u_mod, sign, sign, bits, 0 );
        check_binary_case( Opcode::SUB, u_mod, 0, sign, bits, sign );
        check_binary_case( Opcode::SUB, u_mod, 0, max, bits, 1 );

        check_binary_case( Opcode::MUL, u_mod, max, 2, bits, max - 1 );
        check_binary_case( Opcode::MUL, u_mod, sign, 2, bits, 0 );
        check_binary_case( Opcode::MUL, u_mod, 0, max, bits, 0 );

        check_binary_case( Opcode::AND, no_mod, sign | 3, max - 1, bits, sign | 2 );

        check_binary_case( Opcode::OR, no_mod, sign, 3, bits, sign | 3 );

        check_binary_case( Opcode::XOR, no_mod, max, sign, bits, smax );

        check_binary_case( Opcode::SHL, no_mod, max, 0, bits, max );
        check_binary_case( Opcode::SHL, no_mod, 1, bits - 1, bits, sign );
        check_binary_case( Opcode::SHL, no_mod, max, 1, bits, max - 1 );

        check_binary_case( Opcode::SHR, u_mod, sign, 0, bits, sign );
        check_binary_case( Opcode::SHR, u_mod, sign, 1, bits, sign >> 1 );
        check_binary_case( Opcode::SHR, u_mod, sign, bits - 1, bits, 1 );

        check_binary_case( Opcode::SHR, s_mod, sign, 0, bits, sign );
        check_binary_case( Opcode::SHR, s_mod, sign, 1, bits, sign | ( sign >> 1 ) );
        check_binary_case( Opcode::SHR, s_mod, max, bits - 1, bits, max );

        check_binary_case( Opcode::DIV, u_mod, 0, 1, bits, 0 );
        check_binary_case( Opcode::DIV, u_mod, max, 1, bits, max );
        check_binary_case( Opcode::DIV, u_mod, max, 2, bits, max / 2 );
        check_binary_case( Opcode::DIV, u_mod, sign, 3, bits, sign / 3 );

        check_binary_case( Opcode::REM, u_mod, max, 2, bits, max % 2 );
        check_binary_case( Opcode::REM, u_mod, sign, 3, bits, sign % 3 );
        check_binary_case( Opcode::REM, u_mod, 7, 7, bits, 0 );

        check_binary_case( Opcode::DIV, s_mod, sign, 2, bits, sign | ( sign >> 1 ) );
        check_binary_case( Opcode::DIV, s_mod, max, 2, bits, 0 );
        check_binary_case( Opcode::DIV, s_mod, smax, max - 1, bits, max - smax / 2 + 1 );
        check_binary_case( Opcode::DIV, s_mod, max - 6, max - 2, bits, 2 );

        check_binary_case( Opcode::REM, s_mod, sign, 3, bits, max - ( sign % 3 ) + 1 );
        check_binary_case( Opcode::REM, s_mod, smax, max - 1, bits, smax % 2 );
        check_binary_case( Opcode::REM, s_mod, max - 6, max - 2, bits, max );

        check_rejected_binary_case( Opcode::DIV, u_mod, 0, 0, bits );
        check_rejected_binary_case( Opcode::DIV, s_mod, smax, 0, bits );
        check_rejected_binary_case( Opcode::DIV, s_mod, sign, 0, bits );
        check_rejected_binary_case( Opcode::DIV, s_mod, sign, max, bits );
        check_rejected_binary_case( Opcode::REM, u_mod, max, 0, bits );
        check_rejected_binary_case( Opcode::REM, s_mod, sign, 0, bits );
        check_rejected_binary_case( Opcode::REM, s_mod, sign, max, bits );

        check_binary_case( Opcode::SHL, no_mod, 1, bits, bits, 0 );
        check_binary_case( Opcode::SHR, u_mod, sign, bits, bits, 0 );
        check_binary_case( Opcode::SHR, s_mod, sign, bits, bits, max );
        check_binary_case( Opcode::SHR, s_mod, smax, max, bits, 0 );
        check_binary_case( Opcode::SHL, no_mod, max, max, bits, 0 );
    }
}

SYMSALA_TEST( neg_sign_bit )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        const auto sign = u64( 1 ) << ( bits - 1 );
        const auto one = bits == 32
            ? u64( 0x3f800000 )
            : u64( 0x3ff0000000000000 );

        const std::array input_cases = { u64( 0 ), sign, one, sign | one };

        for_subtests( combinations( input_cases ),
            [ & ]( const auto input )
        {
            EvaluatorFixture f{ { bits / 8, bits / 8 } };

            f.set_local( 0, input );
            f.add_unary( Opcode::NEG, 1, 0, f_mod );

            const auto result = f.evaluate( 1 );

            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = result,
                .expected = f.value( input ^ sign, bits ),
            } );
        } );
    } );
}

SYMSALA_TEST( symbolic_neg_sign_bit )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f{ { bits / 8, bits / 8 } };

        const auto raw = f.ctx.fresh( "floating_bits", f.ctx.bv_sort( bits ) );
        f.set_local( 0, raw );
        f.add_unary( Opcode::NEG, 1, 0, f_mod );

        const auto result = f.evaluate( 1 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = result,
            .expected = raw ^ f.value( u64( 1 ) << ( bits - 1 ), bits ),
        } );
    } );
}

SYMSALA_TEST( wide_concrete_fallback )
{
    EvaluatorFixture f{ { 16, 16, 16 } };

    const Expr lhs = f.ctx.bv_val( u64( 1 ) << 63, 128 );
    const Expr rhs = f.ctx.bv_val( 2, 128 );

    f.set_local( 0, lhs );
    f.set_local( 1, rhs );
    f.add_binary( Opcode::MUL, 2, 0, 1, u_mod );

    const auto actual = f.evaluate( 2 );
    const auto expected = lhs * rhs;

    SYMSALA_CHECK_EQUAL( {
        .actual = actual.width(),
        .expected = 128u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = actual,
        .expected = expected,
    } );
}

SYMSALA_TEST( symbolic_integer_operations )
{
    struct Case
    {
        Opcode opcode;
        bool comparison = false;
    };
    const std::array cases = {
        Case{ Opcode::ADD }, Case{ Opcode::SUB }, Case{ Opcode::MUL },
        Case{ Opcode::AND }, Case{ Opcode::OR }, Case{ Opcode::XOR },
        Case{ Opcode::SHL }, Case{ Opcode::SHR },
        Case{ Opcode::EQUAL, true }, Case{ Opcode::UNEQUAL, true },
        Case{ Opcode::LESS, true }, Case{ Opcode::LESS_EQUAL, true },
        Case{ Opcode::GREATER, true }, Case{ Opcode::GREATER_EQUAL, true }
    };
    const std::array widths = { 8u, 128u };
    const std::array modifiers = { s_mod, u_mod };

    for_subtests( combinations( cases, widths, modifiers ),
        [ & ]( const Case &test, u32 width, Modifier modifier )
    {
        const u64 bytes = width / 8;
        EvaluatorFixture f{ { bytes, bytes, test.comparison ? 1 : bytes } };
        const auto left = f.ctx.fresh( "left", f.ctx.bv_sort( width ) );
        const auto right = f.ctx.fresh( "right", f.ctx.bv_sort( width ) );

        f.set_local( 0, left );
        f.set_local( 1, right );
        f.add_binary( test.opcode, 2, 0, 1, modifier );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.evaluate( 2 ),
            .expected = NativeFixture::reference( test.opcode,
                modifier == s_mod, left, right ),
        } );
    } );
}

SYMSALA_TEST( symbolic_carry )
{
    EvaluatorFixture f{ { 1, 1, 1 } };

    const auto lhs = f.ctx.fresh( "add_lhs", f.ctx.bv_sort( 8 ) );
    const auto rhs = f.ctx.fresh( "add_rhs", f.ctx.bv_sort( 8 ) );

    f.set_local( 0, lhs );
    f.set_local( 1, rhs );
    f.add_binary( Opcode::ADD, 2, 0, 1, u_mod );

    const auto value = f.evaluate( 2 );
    const auto expected = lhs + rhs;

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = value,
        .expected = expected,
    } );

    const auto constraint = ( lhs == f.ctx.bv_ones( 8 ) ) && ( rhs == f.ctx.bv_one( 8 ) );

    check_constrained( f, value, constraint, f.value( 0, 8 ) );
}

SYMSALA_TEST( symbolic_division )
{
    for ( const auto modifier : { s_mod, u_mod } )
    {
        subtest( concat( "DIV_", modifier, "_16_symbolic_high_bit" ), [ = ]
        {
            EvaluatorFixture f{ { 2, 2, 2 } };

            const auto lhs = f.ctx.fresh( "div_lhs", f.ctx.bv_sort( 16 ) );

            f.set_local( 0, lhs );
            f.set_local( 1, u64( 3 ) );
            f.add_binary( Opcode::DIV, 2, 0, 1, modifier );

            const auto value = f.evaluate( 2 );
            const auto divide = modifier == s_mod
                ? sdiv
                : udiv;

            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = value,
                .expected = divide( lhs, f.value( 3, 16 ) ),
            } );

            const auto constraint = lhs == f.value( 0xfff9, 16 );

            check_constrained( f, value, constraint,
                f.value( modifier == s_mod
                    ? 0xfffe
                    : 21843, 16 ) );
        } );
    }
}

SYMSALA_TEST( negative_symbolic_remainder )
{
    EvaluatorFixture f{ { 2, 2, 2 } };

    const auto lhs = f.ctx.fresh( "rem_lhs", f.ctx.bv_sort( 16 ) );

    f.set_local( 0, lhs );
    f.set_local( 1, u64( 3 ) );
    f.add_binary( Opcode::REM, 2, 0, 1, s_mod );

    const auto value = f.evaluate( 2 );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = value,
        .expected = srem( lhs, f.value( 3, 16 ) ),
    } );

    const auto constraint = lhs == f.value( 0xfff9, 16 );

    check_constrained( f, value, constraint, f.value( 0xffff, 16 ) );
}

SYMSALA_TEST( symbolic_right_shift )
{
    for ( const auto modifier : { s_mod, u_mod } )
    {
        subtest( concat( "SHR_", modifier, "_32_symbolic_high_bit" ), [ = ]
        {
            EvaluatorFixture f{ { 4, 4, 4 } };

            const auto lhs = f.ctx.fresh( "shr_lhs", f.ctx.bv_sort( 32 ) );

            f.set_local( 0, lhs );
            f.set_local( 1, u64( 1 ) );
            f.add_binary( Opcode::SHR, 2, 0, 1, modifier );

            const auto value = f.evaluate( 2 );
            const auto shift = modifier == s_mod
                ? ashr
                : lshr;

            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = value,
                .expected = shift( lhs, f.ctx.bv_one( 32 ) ),
            } );

            const auto constraint = lhs == f.value( 0x80000000, 32 );

            check_constrained( f, value, constraint,
                f.value( modifier == s_mod
                    ? 0xc0000000
                    : 0x40000000, 32 ) );
        } );
    }
}

SYMSALA_TEST( integer_comparisons )
{
    const std::array bits_cases = { 8u, 16u, 32u, 64u };

    for_subtests( combinations( bits_cases ),
        [ & ]( const auto bits )
    {
        const auto high = u64( 1 ) << ( bits - 1 );
        const auto low = high - 1;

        check_comparison_case( Opcode::EQUAL, u_mod, high, high, bits, true );
        check_comparison_case( Opcode::EQUAL, u_mod, high, low, bits, false );

        check_comparison_case( Opcode::UNEQUAL, u_mod, high, high, bits, false );
        check_comparison_case( Opcode::UNEQUAL, u_mod, high, low, bits, true );

        const std::array mod_cases = { u_mod, s_mod };

        for_subtests( combinations( mod_cases ),
            [ & ]( const auto mod )
        {
            constexpr auto lt = Opcode::LESS, le = Opcode::LESS_EQUAL,
                gt = Opcode::GREATER, ge = Opcode::GREATER_EQUAL;

            const auto high_less = mod == s_mod;

            check_comparison_case( lt, mod, high, low, bits, high_less );
            check_comparison_case( lt, mod, high, high, bits, false );
            check_comparison_case( lt, mod, low, high, bits, !high_less );

            check_comparison_case( le, mod, high, low, bits, high_less );
            check_comparison_case( le, mod, high, high, bits, true );
            check_comparison_case( le, mod, low, high, bits, !high_less );

            check_comparison_case( gt, mod, high, low, bits, !high_less );
            check_comparison_case( gt, mod, high, high, bits, false );
            check_comparison_case( gt, mod, low, high, bits, high_less );

            check_comparison_case( ge, mod, high, low, bits, !high_less );
            check_comparison_case( ge, mod, high, high, bits, true );
            check_comparison_case( ge, mod, low, high, bits, high_less );
        } );
    } );
}

SYMSALA_TEST( signed_high_bit_comparison )
{
    EvaluatorFixture f{ { 1, 1, 1 } };

    const auto lhs = f.ctx.fresh( "compare_lhs", f.ctx.bv_sort( 8 ) );
    const auto rhs = f.ctx.fresh( "compare_rhs", f.ctx.bv_sort( 8 ) );

    f.set_local( 0, lhs );
    f.set_local( 1, rhs );
    f.add_binary( Opcode::LESS, 2, 0, 1, s_mod );

    const auto value = f.evaluate( 2 );
    const auto expected = ite( slt( lhs, rhs ),
        f.ctx.bv_one( 8 ), f.ctx.bv_zero( 8 ) );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = value,
        .expected = expected,
    } );

    const auto constraint = ( lhs == f.value( 0x80, 8 ) )
        && ( rhs == f.value( 0x7f, 8 ) );

    check_constrained( f, value, constraint, f.value( 1, 8 ) );
}

} // namespace sala::sym::test
