#include "framework.hpp"
#include "fixture/evaluator.hpp"
#include "utils.hpp"

#include <limits>
#include <string>


namespace sala::sym::test
{

constexpr u64 max_value( u32 bits )
{
    return bits == 64 ? std::numeric_limits< u64 >::max() :
        ( u64( 1 ) << bits ) - 1;
}

void binary_case( Opcode opcode, Modifier modifier, u64 lhs, u64 rhs,
    u32 bits, u64 expected, u32 result_bits = 0 )
{
    const auto name = concat( opcode, '_', modifier, '_', bits,
        "_lhs_", lhs, "_rhs_", rhs );

    subtest( name, [ = ]
    {
        const auto output_bits = result_bits ? result_bits : bits;

        EvaluatorFixture f{ { bits / 8, bits / 8, output_bits / 8 } };
        f.set_local( 0, lhs );
        f.set_local( 1, rhs );
        f.add_binary( opcode, 2, 0, 1, modifier );

        const auto actual = f.evaluate( 2 );

        SYMSALA_CHECK_EQUAL( actual.width(), output_bits );
        SYMSALA_CHECK_EXPR( f.solvers, actual, f.value( expected, output_bits ) );
    } );
}

void rejected_binary_case( Opcode opcode, Modifier modifier, u64 lhs, u64 rhs, u32 bits )
{
    subtest( concat( "rejected_", opcode, '_', modifier, '_', bits,
        "_lhs_", lhs, "_rhs_", rhs ), [ = ]
    {
        EvaluatorFixture f{ { bits / 8, bits / 8, bits / 8 } };
        f.set_local( 0, lhs );
        f.set_local( 1, rhs );
        f.set_local( 2, 17 );
        f.add_binary( opcode, 2, 0, 1, modifier );

        SYMSALA_CHECK_THROWS_AS( f.evaluate( 2 ), exc::Unsupported );
        const auto unchanged = f.memory->load( *f.state,
            f.state->frame().locals.at( 2 ), bits / 8 );

        SYMSALA_CHECK_EXPR( f.solvers, unchanged, f.value( 17, bits ) );
        SYMSALA_CHECK_EQUAL( f.state->frame().instruction, 0u );
    } );
}

void comparison_case( Opcode opcode, Modifier modifier,
    u64 lhs, u64 rhs, u32 bits, bool expected )
{
    binary_case( opcode, modifier, lhs, rhs, bits, expected, 8 );
}

void check_constrained( EvaluatorFixture &f, const Expr &result,
    const Expr &constraint, const Expr &expected )
{
    f.solver.add( constraint );
    f.solver.add( f.ctx.make( Expr::Op::Distinct, result, expected ) );

    SYMSALA_CHECK_EQUAL( f.solver.check(), smt::SolverStatus::UNSAT );
}

SYMSALA_TEST( arithmetic )
{
    for ( const auto bits : { 8u, 16u, 32u, 64u } )
    {
        const auto max = max_value( bits );
        const auto sign = u64( 1 ) << ( bits - 1 );
        const auto smax = sign - 1;

        binary_case( Opcode::ADD, u_mod, max, 1, bits, 0 );
        binary_case( Opcode::ADD, u_mod, sign, smax, bits, max );
        binary_case( Opcode::ADD, u_mod, 0, 1, bits, 1 );

        binary_case( Opcode::SUB, u_mod, 0, 1, bits, max );
        binary_case( Opcode::SUB, u_mod, sign, sign, bits, 0 );
        binary_case( Opcode::SUB, u_mod, 0, sign, bits, sign );
        binary_case( Opcode::SUB, u_mod, 0, max, bits, 1 );

        binary_case( Opcode::MUL, u_mod, max, 2, bits, max - 1 );
        binary_case( Opcode::MUL, u_mod, sign, 2, bits, 0 );
        binary_case( Opcode::MUL, u_mod, 0, max, bits, 0 );

        binary_case( Opcode::AND, no_mod, sign | 3, max - 1, bits, sign | 2 );

        binary_case( Opcode::OR, no_mod, sign, 3, bits, sign | 3 );

        binary_case( Opcode::XOR, no_mod, max, sign, bits, smax );

        binary_case( Opcode::SHL, no_mod, max, 0, bits, max );
        binary_case( Opcode::SHL, no_mod, 1, bits - 1, bits, sign );
        binary_case( Opcode::SHL, no_mod, max, 1, bits, max - 1 );

        binary_case( Opcode::SHR, u_mod, sign, 0, bits, sign );
        binary_case( Opcode::SHR, u_mod, sign, 1, bits, sign >> 1 );
        binary_case( Opcode::SHR, u_mod, sign, bits - 1, bits, 1 );

        binary_case( Opcode::SHR, s_mod, sign, 0, bits, sign );
        binary_case( Opcode::SHR, s_mod, sign, 1, bits, sign | ( sign >> 1 ) );
        binary_case( Opcode::SHR, s_mod, max, bits - 1, bits, max );

        binary_case( Opcode::DIV, u_mod, 0, 1, bits, 0 );
        binary_case( Opcode::DIV, u_mod, max, 1, bits, max );
        binary_case( Opcode::DIV, u_mod, max, 2, bits, max / 2 );
        binary_case( Opcode::DIV, u_mod, sign, 3, bits, sign / 3 );

        binary_case( Opcode::REM, u_mod, max, 2, bits, max % 2 );
        binary_case( Opcode::REM, u_mod, sign, 3, bits, sign % 3 );
        binary_case( Opcode::REM, u_mod, 7, 7, bits, 0 );

        binary_case( Opcode::DIV, s_mod, sign, 2, bits, sign | ( sign >> 1 ) );
        binary_case( Opcode::DIV, s_mod, max, 2, bits, 0 );
        binary_case( Opcode::DIV, s_mod, smax, max - 1, bits, max - smax / 2 + 1 );
        binary_case( Opcode::DIV, s_mod, max - 6, max - 2, bits, 2 );

        binary_case( Opcode::REM, s_mod, sign, 3, bits, max - ( sign % 3 ) + 1 );
        binary_case( Opcode::REM, s_mod, smax, max - 1, bits, smax % 2 );
        binary_case( Opcode::REM, s_mod, max - 6, max - 2, bits, max );

        rejected_binary_case( Opcode::DIV, u_mod, 0, 0, bits );
        rejected_binary_case( Opcode::DIV, s_mod, smax, 0, bits );
        rejected_binary_case( Opcode::DIV, s_mod, sign, 0, bits );
        rejected_binary_case( Opcode::DIV, s_mod, sign, max, bits );
        rejected_binary_case( Opcode::REM, u_mod, max, 0, bits );
        rejected_binary_case( Opcode::REM, s_mod, sign, 0, bits );
        rejected_binary_case( Opcode::REM, s_mod, sign, max, bits );

        binary_case( Opcode::SHL, no_mod, 1, bits, bits, 0 );
        binary_case( Opcode::SHR, u_mod, sign, bits, bits, 0 );
        binary_case( Opcode::SHR, s_mod, sign, bits, bits, max );
        binary_case( Opcode::SHR, s_mod, smax, max, bits, 0 );
        binary_case( Opcode::SHL, no_mod, max, max, bits, 0 );
    }
}

SYMSALA_TEST( arithmetic_neg_not_yet_supported )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto sign = u64( 1 ) << ( bits - 1 );
        const auto one = bits == 32 ? u64( 0x3f800000 ) : u64( 0x3ff0000000000000 );

        for ( const auto input : { u64( 0 ), sign, one, sign | one } )
        {
            subtest( concat( "NEG_unsupported_", bits, '_', input ), [ = ]
            {
                EvaluatorFixture f{ { bits / 8, bits / 8 } };
                f.set_local( 0, input );
                f.add_unary( Opcode::NEG, 1, 0, f_mod );

                SYMSALA_CHECK_THROWS_AS( f.evaluate( 1 ), exc::Unsupported );
            } );
        }

        subtest( concat( "NEG_symbolic_unsupported_", bits ), [ = ]
        {
            EvaluatorFixture f{ { bits / 8, bits / 8 } };
            f.set_local( 0, f.ctx.fresh( "floating_bits", f.ctx.bv_sort( bits ) ) );
            f.add_unary( Opcode::NEG, 1, 0, f_mod );

            SYMSALA_CHECK_THROWS_AS( f.evaluate( 1 ), exc::Unsupported );
        } );
    }
}

SYMSALA_TEST( arithmetic_wide_concrete_fallback )
{
    EvaluatorFixture f{ { 16, 16, 16 } };
    const Expr lhs = f.ctx.bv_val( u64( 1 ) << 63, 128 );
    const Expr rhs = f.ctx.bv_val( 2, 128 );

    f.set_local( 0, lhs );
    f.set_local( 1, rhs );
    f.add_binary( Opcode::MUL, 2, 0, 1, u_mod );

    const auto actual = f.evaluate( 2 );
    const auto expected = f.ctx.make( Expr::Op::Mul, lhs, rhs );

    SYMSALA_CHECK_EQUAL( actual.width(), 128u );
    SYMSALA_CHECK_EXPR( f.solvers, actual, expected );
}

SYMSALA_TEST( arithmetic_symbolic )
{
    subtest( "ADD_u32_8_symbolic_carry_dependency", []
    {
        EvaluatorFixture f{ { 1, 1, 1 } };
        const auto lhs = f.ctx.fresh( "add_lhs", f.ctx.bv_sort( 8 ) );
        const auto rhs = f.ctx.fresh( "add_rhs", f.ctx.bv_sort( 8 ) );

        f.set_local( 0, lhs );
        f.set_local( 1, rhs );
        f.add_binary( Opcode::ADD, 2, 0, 1, u_mod );

        const auto value = f.evaluate( 2 );
        const auto expected = f.ctx.make( Expr::Op::Add, lhs, rhs );

        SYMSALA_CHECK_EXPR( f.solvers, value, expected );

        const auto constraint = f.ctx.make( Expr::Op::And,
            f.ctx.make( Expr::Op::Eq, lhs, f.value( 255, 8 ) ),
            f.ctx.make( Expr::Op::Eq, rhs, f.value( 1, 8 ) ) );

        check_constrained( f, value, constraint, f.value( 0, 8 ) );
    } );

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
            const auto op = modifier == s_mod ? Expr::Op::SDiv : Expr::Op::UDiv;
            SYMSALA_CHECK_EXPR( f.solvers, value,
                f.ctx.make( op, lhs, f.value( 3, 16 ) ) );

            const auto constraint = f.ctx.make(
                Expr::Op::Eq, lhs, f.value( 0xfff9, 16 ) );

            check_constrained( f, value, constraint,
                f.value( modifier == s_mod ? 0xfffe : 21843, 16 ) );
        } );
    }

    subtest( "REM_signed_16_symbolic_negative_dividend", []
    {
        EvaluatorFixture f{ { 2, 2, 2 } };
        const auto lhs = f.ctx.fresh( "rem_lhs", f.ctx.bv_sort( 16 ) );

        f.set_local( 0, lhs );
        f.set_local( 1, u64( 3 ) );
        f.add_binary( Opcode::REM, 2, 0, 1, s_mod );

        const auto value = f.evaluate( 2 );
        SYMSALA_CHECK_EXPR( f.solvers, value,
            f.ctx.make( Expr::Op::SRem, lhs, f.value( 3, 16 ) ) );

        const auto constraint = f.ctx.make(
            Expr::Op::Eq, lhs, f.value( 0xfff9, 16 ) );

        check_constrained( f, value, constraint, f.value( 0xffff, 16 ) );
    } );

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
            const auto op = modifier == s_mod ? Expr::Op::AShr : Expr::Op::LShr;
            SYMSALA_CHECK_EXPR( f.solvers, value,
                f.ctx.make( op, lhs, f.value( 1, 32 ) ) );

            const auto constraint = f.ctx.make( Expr::Op::Eq,
                lhs, f.value( 0x80000000, 32 ) );

            check_constrained( f, value, constraint,
                f.value( modifier == s_mod ? 0xc0000000 : 0x40000000, 32 ) );
        } );
    }
}

SYMSALA_TEST( comparison )
{
    for ( const auto bits : { 8u, 16u, 32u, 64u } )
    {
        const auto high = u64( 1 ) << ( bits - 1 );
        const auto low = high - 1;

        comparison_case( Opcode::EQUAL, u_mod, high, high, bits, true );
        comparison_case( Opcode::EQUAL, u_mod, high, low, bits, false );

        comparison_case( Opcode::UNEQUAL, u_mod, high, high, bits, false );
        comparison_case( Opcode::UNEQUAL, u_mod, high, low, bits, true );

        for ( const auto mod : { u_mod, s_mod } )
        {
            constexpr auto lt = Opcode::LESS, le = Opcode::LESS_EQUAL,
                gt = Opcode::GREATER, ge = Opcode::GREATER_EQUAL;

            const auto high_less = mod == s_mod;

            comparison_case( lt, mod, high, low, bits, high_less );
            comparison_case( lt, mod, high, high, bits, false );
            comparison_case( lt, mod, low, high, bits, !high_less );

            comparison_case( le, mod, high, low, bits, high_less );
            comparison_case( le, mod, high, high, bits, true );
            comparison_case( le, mod, low, high, bits, !high_less );

            comparison_case( gt, mod, high, low, bits, !high_less );
            comparison_case( gt, mod, high, high, bits, false );
            comparison_case( gt, mod, low, high, bits, high_less );

            comparison_case( ge, mod, high, low, bits, !high_less );
            comparison_case( ge, mod, high, high, bits, true );
            comparison_case( ge, mod, low, high, bits, high_less );
        }
    }

    subtest( "LESS_signed_8_symbolic_high_bit", []
    {
        EvaluatorFixture f{ { 1, 1, 1 } };
        const auto lhs = f.ctx.fresh( "compare_lhs", f.ctx.bv_sort( 8 ) );
        const auto rhs = f.ctx.fresh( "compare_rhs", f.ctx.bv_sort( 8 ) );

        f.set_local( 0, lhs );
        f.set_local( 1, rhs );
        f.add_binary( Opcode::LESS, 2, 0, 1, s_mod );

        const auto value = f.evaluate( 2 );
        const auto expected = f.ctx.make( Expr::Op::Ite,
            f.ctx.make( Expr::Op::Slt, lhs, rhs ),
            f.value( 1, 8 ), f.value( 0, 8 ) );

        SYMSALA_CHECK_EXPR( f.solvers, value, expected );

        const auto constraint = f.ctx.make( Expr::Op::And,
            f.ctx.make( Expr::Op::Eq, lhs, f.value( 0x80, 8 ) ),
            f.ctx.make( Expr::Op::Eq, rhs, f.value( 0x7f, 8 ) ) );

        check_constrained( f, value, constraint, f.value( 1, 8 ) );
    } );
}

} // namespace sala::sym::test
