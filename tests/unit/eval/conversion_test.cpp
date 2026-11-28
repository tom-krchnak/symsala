#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/evaluator.hpp"
#include "utils.hpp"

#include <array>
#include <limits>
#include <string>

namespace sala::sym::test
{

constexpr u64 mask( unsigned bits )
{
    return bits == 64
        ? std::numeric_limits< u64 >::max()
        : ( u64( 1 ) << bits ) - 1;
}

constexpr u64 high_bit( unsigned bits )
{
    return u64( 1 ) << ( bits - 1 );
}

void check_conversion_case( Opcode opcode, Modifier modifier, unsigned source_bits,
    unsigned target_bits, u64 input, u64 expected, unsigned ptr_bits = 64 )
{
    const auto name = concat( opcode, "_", modifier, "_ptr", ptr_bits,
        "_", source_bits, "_to_", target_bits, "_value_", input );

    subtest( name, [ = ]
    {
        EvaluatorFixture f{ { source_bits / 8, target_bits / 8 }, {}, ptr_bits };

        f.set_local( 0, input );
        f.add_unary( opcode, 1, 0, modifier );

        const auto actual = f.evaluate( 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = actual.width(),
            .expected = target_bits,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = actual,
            .expected = f.value( expected, target_bits ),
        } );
    } );
}

void check_symbolic_conversion_case( Opcode opcode, unsigned source_bits,
    unsigned target_bits, unsigned ptr_bits )
{
    const auto name = concat( opcode, "_unsigned_symbolic_ptr", ptr_bits,
        "_", source_bits, "_to_", target_bits );

    subtest( name, [ = ]
    {
        EvaluatorFixture f{ { source_bits / 8, target_bits / 8 }, {}, ptr_bits };

        const auto input = f.ctx.fresh(
            "conv_input", f.ctx.bv_sort( source_bits ) );

        f.set_local( 0, input );
        f.add_unary( opcode, 1, 0, u_mod );

        const auto actual = f.evaluate( 1 );
        const auto expected = target_bits > source_bits
            ? zext( input, target_bits - source_bits )
            : target_bits < source_bits
                ? extract( input, target_bits - 1, 0 )
                : input;

        SYMSALA_CHECK_EQUAL( {
            .actual = actual.width(),
            .expected = target_bits,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = actual,
            .expected = expected,
        } );

        if ( target_bits > source_bits )
        {
            const auto extracted = extract( actual, target_bits - 1, source_bits );
            const auto expected = f.value( 0, target_bits - source_bits );

            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = extracted,
                .expected = expected,
            } );
        }
        else if ( target_bits < source_bits )
        {
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = actual,
                .expected = extract( input, target_bits - 1, 0 ),
            } );
        }

        const auto probe = ( u64( 1 ) << ( source_bits - 1 ) ) | 0x25;
        const auto raw_value = probe & mask( target_bits );

        f.solver.add( input == f.value( probe, source_bits ) );
        f.solver.add( actual != f.value( raw_value, target_bits ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.solver.check(),
            .expected = smt::SolverStatus::UNSAT,
        } );
    } );
}

SYMSALA_TEST( extend )
{
    constexpr std::array< std::array< unsigned, 2 >, 5 > sizes
    { {
        { 8, 16 }, { 8, 32 }, { 8, 64 }, { 16, 32 }, { 32, 64 }
    } };

    for ( const auto pair : sizes )
    {
        const auto source = pair[ 0 ];
        const auto target = pair[ 1 ];
        const auto sign = u64( 1 ) << ( source - 1 );

        check_conversion_case( Opcode::EXTEND, u_mod, source, target,
            sign | 1, sign | 1 );
        check_conversion_case( Opcode::EXTEND, s_mod, source, target,
            sign | 1, ( mask( target ) ^ mask( source ) ) | sign | 1 );
        check_conversion_case( Opcode::EXTEND, s_mod, source, target,
            sign - 1, sign - 1 );
    }

    check_symbolic_conversion_case( Opcode::EXTEND, 8, 64, 64 );
}

SYMSALA_TEST( symbolic_sign_extension )
{
    constexpr std::array< std::array< unsigned, 2 >, 5 > sizes
    { {
        { 8, 16 }, { 8, 32 }, { 8, 64 }, { 16, 32 }, { 32, 64 }
    } };

    EvaluatorFixture f{ { 1, 8 } };

    const auto input = f.ctx.fresh(
        "extend_signed_input", f.ctx.bv_sort( 8 ) );

    f.set_local( 0, input );
    f.add_unary( Opcode::EXTEND, 1, 0, s_mod );

    const auto actual = f.evaluate( 1 );

    {
        const auto expected = sext( input, 56 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = actual,
            .expected = expected,
        } );
    }
    {
        const auto sign = extract( input, 7, 7 );
        const auto condition = sign == f.ctx.bv_one( 1 );
        const auto expected = ite( condition,
            f.ctx.bv_ones( 56 ), f.ctx.bv_zero( 56 ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = extract( actual, 63, 8 ),
            .expected = expected,
        } );
    }
}

SYMSALA_TEST( truncate )
{
    constexpr std::array< std::array< unsigned, 2 >, 5 > sizes
    { {
        { 16, 8 }, { 32, 8 }, { 64, 8 }, { 32, 16 }, { 64, 32 }
    } };

    for ( const auto pair : sizes )
    {
        const auto source = pair[ 0 ];
        const auto target = pair[ 1 ];

        const auto input = high_bit( source ) | high_bit( target ) | 1;
        check_conversion_case( Opcode::TRUNCATE, u_mod, source, target,
            input, high_bit( target ) | 1 );

        check_conversion_case( Opcode::TRUNCATE, u_mod, source, target,
            mask( source ), mask( target ) );
    }
}

SYMSALA_TEST( symbolic_low_bits )
{
    constexpr std::array< std::array< unsigned, 2 >, 5 > sizes
    { {
        { 16, 8 }, { 32, 8 }, { 64, 8 }, { 32, 16 }, { 64, 32 }
    } };

    EvaluatorFixture f{ { 8, 2 } };

    const auto input = f.ctx.fresh(
        "truncate_input", f.ctx.bv_sort( 64 ) );

    f.set_local( 0, input );
    f.add_unary( Opcode::TRUNCATE, 1, 0, u_mod );

    const auto actual = f.evaluate( 1 );
    const auto expected = extract( input, 15, 0 );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = actual,
        .expected = expected,
    } );
}

SYMSALA_TEST( pointer_conversion )
{
    const std::array ptr_bits_cases = { 32u, 64u };
    const std::array int_bits_cases = { 8u, 16u, 32u, 64u };

    for_subtests( combinations( ptr_bits_cases, int_bits_cases ),
        [ & ]( const auto ptr_bits, const auto int_bits )
    {
        const auto ptr_value = high_bit( ptr_bits ) | 0xa5;
        const auto int_value = high_bit( int_bits ) | 0xa5;

        check_conversion_case( Opcode::P2I, u_mod, ptr_bits, int_bits,
            ptr_value, ptr_value & mask( int_bits ), ptr_bits );

        check_conversion_case( Opcode::I2P, u_mod, int_bits, ptr_bits,
            int_value, int_value & mask( ptr_bits ), ptr_bits );
    } );

    check_symbolic_conversion_case( Opcode::P2I, 64, 32, 64 );
    check_symbolic_conversion_case( Opcode::P2I, 32, 64, 32 );
    check_symbolic_conversion_case( Opcode::I2P, 64, 32, 32 );
    check_symbolic_conversion_case( Opcode::I2P,  8, 64, 64 );
}

} // namespace sala::sym::test
