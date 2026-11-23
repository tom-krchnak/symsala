#include "framework.hpp"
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


void conversion_case( Opcode opcode, Modifier modifier, unsigned source_bits,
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
        SYMSALA_CHECK_EQUAL( actual.width(), target_bits );
        SYMSALA_CHECK_EXPR( f.solvers, actual, f.value( expected, target_bits ) );
    } );
}

void symbolic_conversion_case( Opcode opcode, unsigned source_bits,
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
            ? f.ctx.make( Expr::Op::ZExt, input, target_bits - source_bits )
            : target_bits < source_bits
                ? f.ctx.make( Expr::Op::Extract, input, target_bits - 1, 0 )
                : input;

        SYMSALA_CHECK_EQUAL( actual.width(), target_bits );
        SYMSALA_CHECK_EXPR( f.solvers, actual, expected );

        if ( target_bits > source_bits )
        {
            const auto extracted = f.ctx.make( Expr::Op::Extract,
                actual, target_bits - 1, source_bits );
            const auto expected = f.value( 0, target_bits - source_bits );

            SYMSALA_CHECK_EXPR( f.solvers, extracted, expected );
        }
        else if ( target_bits < source_bits )
        {
            SYMSALA_CHECK_EXPR( f.solvers, actual,
                f.ctx.make( Expr::Op::Extract, input, target_bits - 1, 0 ) );
        }

        const auto probe = ( u64( 1 ) << ( source_bits - 1 ) ) | 0x25;
        const auto raw_value = probe & mask( target_bits );

        f.solver.add( f.ctx.make( Expr::Op::Eq,
            input, f.value( probe, source_bits ) ) );
        f.solver.add( f.ctx.make( Expr::Op::Distinct,
            actual, f.value( raw_value, target_bits ) ) );

        SYMSALA_CHECK_EQUAL( f.solver.check(), smt::SolverStatus::UNSAT );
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

        conversion_case( Opcode::EXTEND, u_mod, source, target,
            sign | 1, sign | 1 );
        conversion_case( Opcode::EXTEND, s_mod, source, target,
            sign | 1, ( mask( target ) ^ mask( source ) ) | sign | 1 );
        conversion_case( Opcode::EXTEND, s_mod, source, target,
            sign - 1, sign - 1 );
    }

    subtest( "EXTEND_signed_symbolic_8_to_64_sign", []
    {
        EvaluatorFixture f{ { 1, 8 } };
        const auto input = f.ctx.fresh(
            "extend_signed_input", f.ctx.bv_sort( 8 ) );

        f.set_local( 0, input );
        f.add_unary( Opcode::EXTEND, 1, 0, s_mod );

        const auto actual = f.evaluate( 1 );

        {
            const auto expected = f.ctx.make( Expr::Op::SExt, input, 56 );
            SYMSALA_CHECK_EXPR( f.solvers, actual, expected );
        }
        {
            const auto sign = f.ctx.make( Expr::Op::Extract, input, 7, 7 );
            const auto condition = f.ctx.make( Expr::Op::Eq, sign, f.value( 1, 1 ) );
            const auto expected = f.ctx.make( Expr::Op::Ite, condition,
                f.value( mask( 56 ), 56 ), f.value( 0, 56 ) );

            SYMSALA_CHECK_EXPR( f.solvers,
                f.ctx.make( Expr::Op::Extract, actual, 63, 8 ), expected );
        }
    } );

    symbolic_conversion_case( Opcode::EXTEND, 8, 64, 64 );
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
        conversion_case( Opcode::TRUNCATE, u_mod, source, target,
            input, high_bit( target ) | 1 );

        conversion_case( Opcode::TRUNCATE, u_mod, source, target,
            mask( source ), mask( target ) );
    }

    subtest( "TRUNCATE_unsigned_symbolic_64_to_16_low_bits", []
    {
        EvaluatorFixture f{ { 8, 2 } };
        const auto input = f.ctx.fresh(
            "truncate_input", f.ctx.bv_sort( 64 ) );

        f.set_local( 0, input );
        f.add_unary( Opcode::TRUNCATE, 1, 0, u_mod );

        const auto actual = f.evaluate( 1 );
        const auto expected = f.ctx.make( Expr::Op::Extract, input, 15, 0 );

        SYMSALA_CHECK_EXPR( f.solvers, actual, expected );
    } );
}

SYMSALA_TEST( pointer_conversion )
{
    for ( const auto ptr_bits : { 32u, 64u } )
    {
        for ( const auto int_bits : { 8u, 16u, 32u, 64u } )
        {
            const auto ptr_value = high_bit( ptr_bits ) | 0xa5;
            const auto int_value = high_bit( int_bits ) | 0xa5;

            conversion_case( Opcode::P2I, u_mod, ptr_bits, int_bits,
                ptr_value, ptr_value & mask( int_bits ), ptr_bits );

            conversion_case( Opcode::I2P, u_mod, int_bits, ptr_bits,
                int_value, int_value & mask( ptr_bits ), ptr_bits );
        }
    }

    symbolic_conversion_case( Opcode::P2I, 64, 32, 64 );
    symbolic_conversion_case( Opcode::P2I, 32, 64, 32 );
    symbolic_conversion_case( Opcode::I2P, 64, 32, 32 );
    symbolic_conversion_case( Opcode::I2P,  8, 64, 64 );
}

} // namespace sala::sym::test
