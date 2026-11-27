#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "smt/error.hpp"

#include <array>
#include <limits>
#include <type_traits>


namespace sala::sym::test
{

static_assert( std::is_same_v< decltype( Expr{} == Expr{} ), Expr > );
static_assert( !std::is_convertible_v< Expr, bool > );
static_assert( std::is_same_v< decltype( Expr{}.width() ), u32 > );
static_assert( std::is_same_v< decltype( Expr{}.child_count() ), u32 > );
static_assert( std::is_const_v< decltype( Expr::Context::TRUE ) > );
static_assert( std::is_const_v< decltype( Expr::Context::FALSE ) > );

// Raw make() calls here deliberately provide reference constructions for the helpers.
SYMSALA_TEST( expression_helpers )
{
    subtest( "context_boolean_constants_preserve_value_and_owner", []
    {
        ExprHelpersFixture f;
        SYMSALA_CHECK( f.ctx.TRUE.valid()
            && f.ctx.TRUE.is_bool() && f.ctx.TRUE.is_true() );
        SYMSALA_CHECK( f.ctx.FALSE.valid()
            && f.ctx.FALSE.is_bool() && f.ctx.FALSE.is_false() );
        SYMSALA_CHECK( &f.ctx.TRUE.ctx() == &f.ctx );
        SYMSALA_CHECK( &f.ctx.FALSE.ctx() == &f.ctx );
        SYMSALA_CHECK( f.ctx.bool_val( true ).identical( f.ctx.TRUE ) );
        SYMSALA_CHECK( f.ctx.bool_val( false ).identical( f.ctx.FALSE ) );
        f.check( !f.ctx.TRUE, f.ctx.FALSE );
        f.check( !f.ctx.FALSE, f.ctx.TRUE );

        auto copy = f.ctx.TRUE;
        copy = f.ctx.FALSE;
        SYMSALA_CHECK( copy.is_false() );
        SYMSALA_CHECK( f.ctx.TRUE.is_true() );

        smt::Context other( smt::ProviderKind::Z3 );
        SYMSALA_CHECK( !f.ctx.TRUE.identical( other.terms().TRUE ) );
        SYMSALA_CHECK_THROWS_AS( f.ctx.TRUE && other.terms().TRUE, exc::Error );
    } );

    subtest( "context_bitvector_constants_preserve_width_and_owner", []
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
                SYMSALA_CHECK_EQUAL( value.width(), bits );
                SYMSALA_CHECK( &value.ctx() == &f.ctx );
            }

            SYMSALA_CHECK_EQUAL( zero.numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( one.numeral_u64(), 1u );
            f.check( ones + one, zero );
            f.check( ones | zero, ones );

            if ( bits >= 64 )
            {
                f.check( extract( ones, 63, 0 ),
                    f.bv( std::numeric_limits< u64 >::max(), 64 ) );
            }
        }
    } );

    subtest( "bitvector_constants_reject_empty_widths_and_do_not_share_contexts", []
    {
        ExprHelpersFixture f;
        SYMSALA_CHECK_THROWS_AS( f.ctx.bv_zero( 0 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.ctx.bv_one( 0 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.ctx.bv_ones( 0 ), exc::Error );
        smt::Context other( smt::ProviderKind::Z3 );
        SYMSALA_CHECK_THROWS_AS( f.ctx.bv_zero( 8 )
            + other.terms().bv_zero( 8 ), exc::Error );
    } );

    subtest( "bitvector_arithmetic_operators", []
    {
        ExprHelpersFixture f;
        f.check( f.bv( 255 ) + f.bv( 1 ), f.bv( 0 ) );
        f.check( f.bv( 0 ) - f.bv( 1 ), f.bv( 255 ) );
        f.check( f.bv( 0x80 ) * f.bv( 2 ), f.bv( 0 ) );
        f.check( -f.bv( 3 ), f.bv( 253 ) );
        f.check( f.bv( 0x80 ) / f.bv( 2 ), f.bv( 0xc0 ) );
        f.check( f.bv( 0x80 ) % f.bv( 3 ), f.bv( 0xfe ) );
    } );

    subtest( "explicit_signed_and_unsigned_division_and_remainder", []
    {
        ExprHelpersFixture f;
        f.check( udiv( f.bv( 0x80 ), f.bv( 2 ) ), f.bv( 0x40 ) );
        f.check( sdiv( f.bv( 0x80 ), f.bv( 2 ) ), f.bv( 0xc0 ) );
        f.check( urem( f.bv( 0x80 ), f.bv( 3 ) ), f.bv( 2 ) );
        f.check( srem( f.bv( 0x80 ), f.bv( 3 ) ), f.bv( 0xfe ) );
    } );

    subtest( "signed_comparison_operator_defaults", []
    {
        ExprHelpersFixture f;
        const auto negative = f.bv( 255 );
        const auto zero = f.bv( 0 );
        const auto yes = f.ctx.bool_val( true );

        f.check( negative < zero, yes );
        f.check( negative <= zero, yes );
        f.check( zero > negative, yes );
        f.check( zero >= negative, yes );
        f.check( negative <= negative, yes );
        f.check( negative >= negative, yes );
        f.check( ult( negative, zero ), !yes );
        f.check( ugt( negative, zero ), yes );
    } );

    subtest( "named_bitvector_helpers_preserve_operations", []
    {
        ExprHelpersFixture f;
        const auto a = f.symbolic();
        const auto b = f.symbolic();
        using Binary = Expr ( * )( const Expr &, const Expr & );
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
            f.check( helper( a, b ), f.ctx.make( op, a, b ) );
    } );

    subtest( "bitvector_boolean_operations_and_shifts", []
    {
        ExprHelpersFixture f;
        f.check( f.bv( 0x81 ) & f.bv( 0x0f ), f.bv( 1 ) );
        f.check( f.bv( 0x80 ) | f.bv( 3 ), f.bv( 0x83 ) );
        f.check( f.bv( 0x81 ) ^ f.bv( 0x0f ), f.bv( 0x8e ) );
        f.check( ~f.bv( 0x81 ), f.bv( 0x7e ) );
        f.check( shl( f.bv( 0x81 ), f.bv( 1 ) ), f.bv( 2 ) );
        f.check( lshr( f.bv( 0x80 ), f.bv( 1 ) ), f.bv( 0x40 ) );
        f.check( ashr( f.bv( 0x80 ), f.bv( 1 ) ), f.bv( 0xc0 ) );
    } );

    subtest( "boolean_operators_and_implication", []
    {
        ExprHelpersFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        f.check( a & b, a && b );
        f.check( a | b, a || b );
        f.check( a ^ b, distinct( a, b ) );
        f.check( ~a, !a );
        f.check( implies( a, b ), !a || b );
        f.check( eq( a, b ), a == b );
        f.check( distinct( a, b ), a != b );

        unsigned evaluated = 0;
        auto operand = [ & ] { ++evaluated; return f.ctx.bool_val( false ); };
        const auto result = operand() && operand();

        SYMSALA_CHECK_EQUAL( evaluated, 2u );
        f.check( result, f.ctx.bool_val( false ) );
    } );

    subtest( "equality_is_distinct_from_structural_identity", []
    {
        ExprHelpersFixture f;
        const auto a = f.symbolic();
        const auto b = f.symbolic();
        const auto copy = a;
        SYMSALA_CHECK( ( a == b ).is_bool() );

        f.check( eq( a, b ), f.ctx.make( Expr::Op::Eq, a, b ) );
        SYMSALA_CHECK( a.identical( copy ) );
        SYMSALA_CHECK_EQUAL( a.identity_hash(), copy.identity_hash() );
        SYMSALA_CHECK( !a.identical( b ) );
        SYMSALA_CHECK( Expr{}.identical( Expr{} ) );
        SYMSALA_CHECK( !a.identical( Expr{} ) );

        smt::Context other( smt::ProviderKind::Z3 );
        SYMSALA_CHECK( !a.identical( other.terms().bv_val( 0, 8 ) ) );
    } );

    subtest( "ite_arrays_and_different_width_concatenation", []
    {
        ExprHelpersFixture f;
        const auto guard = f.ctx.fresh( "guard", f.ctx.bool_sort() );

        f.check( ite( guard, f.bv( 1 ), f.bv( 2 ) ),
            f.ctx.make( Expr::Op::Ite, guard, f.bv( 1 ), f.bv( 2 ) ) );
        const auto bytes = f.ctx.const_array( f.ctx.bv_sort( 32 ), f.bv( 0 ) );
        const auto index = f.ctx.fresh( "index", f.ctx.bv_sort( 32 ) );
        const auto changed = store( bytes, index, f.bv( 42 ) );

        f.check( select( changed, index ), f.bv( 42 ) );
        f.check( ite( guard, changed, bytes ),
            f.ctx.make( Expr::Op::Ite, guard, changed, bytes ) );
        f.check( bytes == bytes, f.ctx.bool_val( true ) );
        f.check( sala::sym::concat( f.bv( 0xab ),
            f.bv( 0xcdef, 16 ) ), f.bv( 0xabcdef, 24 ) );
    } );

    subtest( "extensions_and_extraction", []
    {
        ExprHelpersFixture f;
        f.check( zext( f.bv( 0x80 ), 8 ), f.bv( 0x0080, 16 ) );
        f.check( sext( f.bv( 0x80 ), 8 ), f.bv( 0xff80, 16 ) );
        f.check( zext( f.bv( 7 ), 0 ), f.bv( 7 ) );
        f.check( sext( f.bv( 7 ), 0 ), f.bv( 7 ) );
        f.check( extract( f.bv( 0xabcd, 16 ), 11, 4 ), f.bv( 0xbc ) );
        f.check( f.bv( 0xabcd, 16 ).extract( 15, 8 ), f.bv( 0xab ) );
    } );

    subtest( "rejects_invalid_contexts_and_sort_mismatches", []
    {
        ExprHelpersFixture f;
        const auto a = f.symbolic();
        const auto boolean = f.ctx.bool_val( true );
        smt::Context other( smt::ProviderKind::Z3 );
        const auto foreign = other.terms().bv_val( 1, 8 );
        constexpr auto max_u32 = std::numeric_limits< u32 >::max();

        SYMSALA_CHECK_THROWS_AS( a + foreign, exc::Error );
        SYMSALA_CHECK_THROWS_AS( a == foreign, exc::Error );
        SYMSALA_CHECK_THROWS_AS( a + f.bv( 1, 16 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( a & boolean, exc::Error );
        SYMSALA_CHECK_THROWS_AS( boolean + boolean, exc::Error );
        SYMSALA_CHECK_THROWS_AS( !a, exc::Error );
        SYMSALA_CHECK_THROWS_AS( a && a, exc::Error );
        SYMSALA_CHECK_THROWS_AS( ite( a, a, a ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( ite( boolean, a, foreign ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( Expr{} + a, exc::Error );
        SYMSALA_CHECK_THROWS_AS( ~Expr{}, exc::Error );
        SYMSALA_CHECK_THROWS_AS( zext( boolean, 1 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( sext( a, max_u32 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( extract( a, 8, 0 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( a.extract( 2, 3 ), exc::Error );
    } );

    subtest( "floating_helpers_validate_arguments_and_preserve_backend_unsupported", []
    {
        ExprHelpersFixture f;
        const auto target = f.ctx.fp_sort( 8, 24 );
        const auto bits = f.bv( 0x3f800000, 32 );
        SYMSALA_CHECK_THROWS_AS( fp_from_bits( bits, target ), smt::Unsupported );
        SYMSALA_CHECK_THROWS_AS( bv_to_fp( bits, target, true ), smt::Unsupported );
        SYMSALA_CHECK_THROWS_AS( bv_to_fp( bits, target, false ), smt::Unsupported );
        SYMSALA_CHECK_THROWS_AS( fp_from_bits( f.bv( 1 ), target ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( fp_is_nan( bits ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( fp_to_bits( bits ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( fp_to_bv( bits, 8, true ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( fp_convert( bits, target ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( fp_from_bits( bits, f.ctx.bv_sort( 32 ) ), exc::Error );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto fp_sort = other.terms().fp_sort( 8, 24 );
        SYMSALA_CHECK_THROWS_AS( fp_from_bits( bits, fp_sort ), exc::Error );

        for ( const auto helper : { fp_eq, fp_lt, fp_le, fp_gt, fp_ge } )
            SYMSALA_CHECK_THROWS_AS( helper( bits, bits ), exc::Error );
    } );
}

} // namespace sala::sym::test
