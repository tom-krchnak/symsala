#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "smt/error.hpp"

#include <array>
#include <limits>
#include <type_traits>

namespace sala::sym::test
{

SYMSALA_CHECK_TYPE( Expr, Expr{} == Expr{} );
static_assert( !std::is_convertible_v< Expr, bool > );
SYMSALA_CHECK_TYPE( u32, Expr{}.width() );
SYMSALA_CHECK_TYPE( u32, Expr{}.child_count() );
static_assert( std::is_const_v< decltype( Expr::Context::TRUE ) > );
static_assert( std::is_const_v< decltype( Expr::Context::FALSE ) > );

// Raw make() calls here deliberately provide reference constructions for the helpers.
SYMSALA_TEST( expression_helpers_context_boolean_constants_preserve_value_and_owner )
{
    ExprHelpersFixture f;

    SYMSALA_CHECK( f.ctx.TRUE.valid()
        && f.ctx.TRUE.is_bool() && f.ctx.TRUE.is_true() );
    SYMSALA_CHECK( f.ctx.FALSE.valid()
        && f.ctx.FALSE.is_bool() && f.ctx.FALSE.is_false() );
    SYMSALA_CHECK_EQUAL( {
        .actual = &f.ctx.TRUE.ctx(),
        .expected = &f.ctx,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &f.ctx.FALSE.ctx(),
        .expected = &f.ctx,
    } );
    SYMSALA_CHECK( f.ctx.bool_val( true ).identical( f.ctx.TRUE ) );
    SYMSALA_CHECK( f.ctx.bool_val( false ).identical( f.ctx.FALSE ) );
    f.check( {
        .actual = !f.ctx.TRUE,
        .expected = f.ctx.FALSE,
    } );
    f.check( {
        .actual = !f.ctx.FALSE,
        .expected = f.ctx.TRUE,
    } );

    auto copy = f.ctx.TRUE;

    copy = f.ctx.FALSE;
    SYMSALA_CHECK( copy.is_false() );
    SYMSALA_CHECK( f.ctx.TRUE.is_true() );

    smt::Context other( smt::ProviderKind::Z3 );
    SYMSALA_CHECK( !f.ctx.TRUE.identical( other.terms().TRUE ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.TRUE && other.terms().TRUE );
}

SYMSALA_TEST( expression_helpers_context_bitvector_constants_preserve_width_and_owner )
{
    ExprHelpersFixture f;

    for ( const auto bits : { 1u, 8u, 16u, 32u, 64u, 65u, 128u } )
    {
        const auto zero = f.ctx.bv_zero( bits );
        const auto one = f.ctx.bv_one( bits );
        const auto ones = f.ctx.bv_ones( bits );

        for ( const auto &value : { zero, one, ones } )
        {
            SYMSALA_CHECK( value.is_bv() );
            SYMSALA_CHECK_EQUAL( {
                .actual = value.width(),
                .expected = bits,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = &value.ctx(),
                .expected = &f.ctx,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = zero.numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = one.numeral_u64(),
            .expected = 1u,
        } );
        f.check( {
            .actual = ones + one,
            .expected = zero,
        } );
        f.check( {
            .actual = ones | zero,
            .expected = ones,
        } );

        if ( bits >= 64 )
        {
            f.check( {
                .actual = extract( ones, 63, 0 ),
                .expected = f.bv( std::numeric_limits< u64 >::max(), 64 ),
            } );
        }
    }
}

SYMSALA_TEST( expression_helpers_bitvector_constants_reject_empty_widths_and_do_not_share_contexts )
{
    ExprHelpersFixture f;

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.bv_zero( 0 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.bv_one( 0 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.bv_ones( 0 ) );

    smt::Context other( smt::ProviderKind::Z3 );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.bv_zero( 8 ) + other.terms().bv_zero( 8 ) );
}

SYMSALA_TEST( expression_helpers_bitvector_arithmetic_operators )
{
    ExprHelpersFixture f;

    f.check( {
        .actual = f.bv( 255 ) + f.bv( 1 ),
        .expected = f.bv( 0 ),
    } );
    f.check( {
        .actual = f.bv( 0 ) - f.bv( 1 ),
        .expected = f.bv( 255 ),
    } );
    f.check( {
        .actual = f.bv( 0x80 ) * f.bv( 2 ),
        .expected = f.bv( 0 ),
    } );
    f.check( {
        .actual = -f.bv( 3 ),
        .expected = f.bv( 253 ),
    } );
    f.check( {
        .actual = f.bv( 0x80 ) / f.bv( 2 ),
        .expected = f.bv( 0xc0 ),
    } );
    f.check( {
        .actual = f.bv( 0x80 ) % f.bv( 3 ),
        .expected = f.bv( 0xfe ),
    } );
}

SYMSALA_TEST( expression_helpers_explicit_signed_and_unsigned_division_and_remainder )
{
    ExprHelpersFixture f;

    f.check( {
        .actual = udiv( f.bv( 0x80 ), f.bv( 2 ) ),
        .expected = f.bv( 0x40 ),
    } );
    f.check( {
        .actual = sdiv( f.bv( 0x80 ), f.bv( 2 ) ),
        .expected = f.bv( 0xc0 ),
    } );
    f.check( {
        .actual = urem( f.bv( 0x80 ), f.bv( 3 ) ),
        .expected = f.bv( 2 ),
    } );
    f.check( {
        .actual = srem( f.bv( 0x80 ), f.bv( 3 ) ),
        .expected = f.bv( 0xfe ),
    } );
}

SYMSALA_TEST( expression_helpers_signed_comparison_operator_defaults )
{
    ExprHelpersFixture f;

    const auto negative = f.bv( 255 );
    const auto zero = f.bv( 0 );
    const auto yes = f.ctx.bool_val( true );

    f.check( {
        .actual = negative < zero,
        .expected = yes,
    } );
    f.check( {
        .actual = negative <= zero,
        .expected = yes,
    } );
    f.check( {
        .actual = zero > negative,
        .expected = yes,
    } );
    f.check( {
        .actual = zero >= negative,
        .expected = yes,
    } );
    f.check( {
        .actual = negative <= negative,
        .expected = yes,
    } );
    f.check( {
        .actual = negative >= negative,
        .expected = yes,
    } );
    f.check( {
        .actual = ult( negative, zero ),
        .expected = !yes,
    } );
    f.check( {
        .actual = ugt( negative, zero ),
        .expected = yes,
    } );
}

SYMSALA_TEST( expression_helpers_named_bitvector_helpers_preserve_operations )
{
    using Binary = Expr ( * )( const Expr &, const Expr & );

    ExprHelpersFixture f;

    const auto a = f.symbolic();
    const auto b = f.symbolic();
    const std::array< std::pair< Binary, Expr::Op >, 15 > cases{{
        { udiv, Expr::Op::UDiv },
        { sdiv, Expr::Op::SDiv },
        { urem, Expr::Op::URem },
        { srem, Expr::Op::SRem },
        { ult,  Expr::Op::Ult  },
        { ule,  Expr::Op::Ule  },
        { ugt,  Expr::Op::Ugt  },
        { uge,  Expr::Op::Uge  },
        { slt,  Expr::Op::Slt  },
        { sle,  Expr::Op::Sle  },
        { sgt,  Expr::Op::Sgt  },
        { sge,  Expr::Op::Sge  },
        { shl,  Expr::Op::Shl  },
        { lshr, Expr::Op::LShr },
        { ashr, Expr::Op::AShr }
    }};
    for ( const auto &[ helper, op ] : cases )
    {
        f.check( {
            .actual = helper( a, b ),
            .expected = f.ctx.make( op, a, b ),
        } );
    }
}

SYMSALA_TEST( expression_helpers_bitvector_boolean_operations_and_shifts )
{
    ExprHelpersFixture f;

    f.check( {
        .actual = f.bv( 0x81 ) & f.bv( 0x0f ),
        .expected = f.bv( 1 ),
    } );
    f.check( {
        .actual = f.bv( 0x80 ) | f.bv( 3 ),
        .expected = f.bv( 0x83 ),
    } );
    f.check( {
        .actual = f.bv( 0x81 ) ^ f.bv( 0x0f ),
        .expected = f.bv( 0x8e ),
    } );
    f.check( {
        .actual = ~f.bv( 0x81 ),
        .expected = f.bv( 0x7e ),
    } );
    f.check( {
        .actual = shl( f.bv( 0x81 ), f.bv( 1 ) ),
        .expected = f.bv( 2 ),
    } );
    f.check( {
        .actual = lshr( f.bv( 0x80 ), f.bv( 1 ) ),
        .expected = f.bv( 0x40 ),
    } );
    f.check( {
        .actual = ashr( f.bv( 0x80 ), f.bv( 1 ) ),
        .expected = f.bv( 0xc0 ),
    } );
}

SYMSALA_TEST( expression_helpers_boolean_operators_and_implication )
{
    ExprHelpersFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );

    f.check( {
        .actual = a & b,
        .expected = a && b,
    } );
    f.check( {
        .actual = a | b,
        .expected = a || b,
    } );
    f.check( {
        .actual = a ^ b,
        .expected = distinct( a, b ),
    } );
    f.check( {
        .actual = ~a,
        .expected = !a,
    } );
    f.check( {
        .actual = implies( a, b ),
        .expected = !a || b,
    } );
    f.check( {
        .actual = eq( a, b ),
        .expected = a == b,
    } );
    f.check( {
        .actual = distinct( a, b ),
        .expected = a != b,
    } );

    unsigned evaluated = 0;
    auto operand = [ & ] { ++evaluated; return f.ctx.bool_val( false ); };
    const auto result = operand() && operand();

    SYMSALA_CHECK_EQUAL( {
        .actual = evaluated,
        .expected = 2u,
    } );
    f.check( {
        .actual = result,
        .expected = f.ctx.bool_val( false ),
    } );
}

SYMSALA_TEST( expression_helpers_equality_is_distinct_from_structural_identity )
{
    ExprHelpersFixture f;

    const auto a = f.symbolic();
    const auto b = f.symbolic();
    const auto copy = a;

    SYMSALA_CHECK( ( a == b ).is_bool() );

    f.check( {
        .actual = eq( a, b ),
        .expected = f.ctx.make( Expr::Op::Eq, a, b ),
    } );
    SYMSALA_CHECK( a.identical( copy ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = a.identity_hash(),
        .expected = copy.identity_hash(),
    } );
    SYMSALA_CHECK( !a.identical( b ) );
    SYMSALA_CHECK( Expr{}.identical( Expr{} ) );
    SYMSALA_CHECK( !a.identical( Expr{} ) );

    smt::Context other( smt::ProviderKind::Z3 );
    SYMSALA_CHECK( !a.identical( other.terms().bv_val( 0, 8 ) ) );
}

SYMSALA_TEST( expression_helpers_ite_arrays_and_different_width_concatenation )
{
    ExprHelpersFixture f;

    const auto guard = f.ctx.fresh( "guard", f.ctx.bool_sort() );

    f.check( {
        .actual = ite( guard, f.bv( 1 ), f.bv( 2 ) ),
        .expected = f.ctx.make( Expr::Op::Ite, guard, f.bv( 1 ), f.bv( 2 ) ),
    } );

    const auto bytes = f.ctx.const_array( f.ctx.bv_sort( 32 ), f.bv( 0 ) );
    const auto index = f.ctx.fresh( "index", f.ctx.bv_sort( 32 ) );
    const auto changed = store( bytes, index, f.bv( 42 ) );

    f.check( {
        .actual = select( changed, index ),
        .expected = f.bv( 42 ),
    } );
    f.check( {
        .actual = ite( guard, changed, bytes ),
        .expected = f.ctx.make( Expr::Op::Ite, guard, changed, bytes ),
    } );
    f.check( {
        .actual = bytes == bytes,
        .expected = f.ctx.bool_val( true ),
    } );
    f.check( {
        .actual = sala::sym::concat( f.bv( 0xab ),
            f.bv( 0xcdef, 16 ) ),
        .expected = f.bv( 0xabcdef, 24 ),
    } );
}

SYMSALA_TEST( expression_helpers_extensions_and_extraction )
{
    ExprHelpersFixture f;

    f.check( {
        .actual = zext( f.bv( 0x80 ), 8 ),
        .expected = f.bv( 0x0080, 16 ),
    } );
    f.check( {
        .actual = sext( f.bv( 0x80 ), 8 ),
        .expected = f.bv( 0xff80, 16 ),
    } );
    f.check( {
        .actual = zext( f.bv( 7 ), 0 ),
        .expected = f.bv( 7 ),
    } );
    f.check( {
        .actual = sext( f.bv( 7 ), 0 ),
        .expected = f.bv( 7 ),
    } );
    f.check( {
        .actual = extract( f.bv( 0xabcd, 16 ), 11, 4 ),
        .expected = f.bv( 0xbc ),
    } );
    f.check( {
        .actual = f.bv( 0xabcd, 16 ).extract( 15, 8 ),
        .expected = f.bv( 0xab ),
    } );
}

SYMSALA_TEST( expression_helpers_rejects_invalid_contexts_and_sort_mismatches )
{
    ExprHelpersFixture f;

    const auto a = f.symbolic();
    const auto boolean = f.ctx.bool_val( true );
    smt::Context other( smt::ProviderKind::Z3 );
    const auto foreign = other.terms().bv_val( 1, 8 );
    constexpr auto max_u32 = std::numeric_limits< u32 >::max();

    SYMSALA_CHECK_THROWS_AS( exc::Error, a + foreign );
    SYMSALA_CHECK_THROWS_AS( exc::Error, a == foreign );
    SYMSALA_CHECK_THROWS_AS( exc::Error, a + f.bv( 1, 16 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, a & boolean );
    SYMSALA_CHECK_THROWS_AS( exc::Error, boolean + boolean );
    SYMSALA_CHECK_THROWS_AS( exc::Error, !a );
    SYMSALA_CHECK_THROWS_AS( exc::Error, a && a );
    SYMSALA_CHECK_THROWS_AS( exc::Error, ite( a, a, a ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, ite( boolean, a, foreign ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, Expr{} + a );
    SYMSALA_CHECK_THROWS_AS( exc::Error, ~Expr{} );
    SYMSALA_CHECK_THROWS_AS( exc::Error, zext( boolean, 1 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, sext( a, max_u32 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, extract( a, 8, 0 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, a.extract( 2, 3 ) );
}

SYMSALA_TEST( expression_helpers_floating_helpers_validate_arguments_and_preserve_backend_unsupported )
{
    ExprHelpersFixture f;

    const auto target = f.ctx.fp_sort( 8, 24 );
    const auto bits = f.bv( 0x3f800000, 32 );

    SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
        fp_from_bits( bits, target ) );
    SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
        bv_to_fp( bits, target, true ) );
    SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
        bv_to_fp( bits, target, false ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_from_bits( f.bv( 1 ), target ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_is_nan( bits ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_to_bits( bits ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_to_bv( bits, 8, true ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_convert( bits, target ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_from_bits( bits, f.ctx.bv_sort( 32 ) ) );

    smt::Context other( smt::ProviderKind::Z3 );
    const auto fp_sort = other.terms().fp_sort( 8, 24 );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        fp_from_bits( bits, fp_sort ) );

    for ( const auto helper : { fp_eq, fp_lt, fp_le, fp_gt, fp_ge } )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            helper( bits, bits ) );
    }
}

} // namespace sala::sym::test
