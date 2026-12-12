#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "smt/error.hpp"
#include "fixture/backend_faults.hpp"

#include <array>
#include <limits>
#include <string>
#include <string_view>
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
SYMSALA_TEST( boolean_constants )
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

SYMSALA_TEST( simplify_literals_skips_backend )
{
    BackendFaultFixture f;
    const std::array literals = {
        f.ctx.TRUE, f.ctx.FALSE, f.ctx.bv_zero( 8 ), f.ctx.bv_ones( 128 )
    };
    const auto before = f.faults.simplifications;

    for ( const auto &literal : literals )
    {
        SYMSALA_CHECK( literal.simplify().identical( literal ) );
        SYMSALA_CHECK( literal.simplify( 1 ).identical( literal ) );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.simplifications,
        .expected = before
    } );

    const auto value = f.ctx.fresh( "value", f.ctx.bv_sort( 32 ) );
    (void) value.simplify();
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.simplifications,
        .expected = before + 1
    } );
}

SYMSALA_TEST( bitvector_constants )
{
    ExprHelpersFixture f;

    const std::array bits_cases = { 1u, 8u, 16u, 32u, 64u, 65u, 128u };

    for_subtests( combinations( bits_cases ),
        [ & ]( const auto bits )
    {
        const auto zero = f.ctx.bv_zero( bits );
        const auto one = f.ctx.bv_one( bits );
        const auto ones = f.ctx.bv_ones( bits );

        const std::array value_cases = { zero, one, ones };

        for_subtests( combinations( value_cases ),
            [ & ]( const auto &value )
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
        } );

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
    } );
}

SYMSALA_TEST( bitvector_width_and_owner )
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

SYMSALA_TEST( decimal_bitvector_constants )
{
    ExprHelpersFixture f;

    f.check( {
        .actual = f.ctx.bv_val( "0", 8 ),
        .expected = f.ctx.bv_zero( 8 ),
    } );
    f.check( {
        .actual = f.ctx.bv_val( "255", 8 ),
        .expected = f.bv( 255 ),
    } );

    const auto wide = f.ctx.bv_val( "18446744073709551616", 128 );
    SYMSALA_CHECK( wide.is_bv() );
    SYMSALA_CHECK_EQUAL( {
        .actual = wide.width(),
        .expected = 128u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &wide.ctx(),
        .expected = &f.ctx,
    } );
    f.check( {
        .actual = wide,
        .expected = concat( f.bv( 1, 64 ), f.bv( 0, 64 ) ),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = wide.numeral_string(),
        .expected = "18446744073709551616",
    } );
    f.check( {
        .actual = f.ctx.bv_val( "340282366920938463463374607431768211455", 128 ),
        .expected = f.ctx.bv_ones( 128 ),
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.bv_val( "1", 0 ) );
}

SYMSALA_TEST( named_symbols )
{
    ExprHelpersFixture f;

    const auto sort = f.ctx.bv_sort( 32 );
    const auto value = f.ctx.named( "value", sort );
    SYMSALA_CHECK( value.is_bv() );
    SYMSALA_CHECK_EQUAL( {
        .actual = value.width(),
        .expected = 32u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &value.ctx(),
        .expected = &f.ctx,
    } );
    SYMSALA_CHECK( value.identical( f.ctx.named( "value", sort ) ) );
    SYMSALA_CHECK( !value.identical( f.ctx.named( "other", sort ) ) );
    SYMSALA_CHECK( !value.identical( f.ctx.fresh( "value", sort ) ) );
    SYMSALA_CHECK( f.ctx.named( "condition", f.ctx.bool_sort() ).is_bool() );

    smt::Context other( smt::ProviderKind::Z3 );
    SYMSALA_CHECK( !value.identical(
        other.terms().named( "value", other.terms().bv_sort( 32 ) ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.named( "foreign", other.terms().bv_sort( 32 ) ) );
}

SYMSALA_TEST( text_buffers_need_only_outlive_the_call )
{
    ExprHelpersFixture f;
    const auto sort = f.ctx.bv_sort( 32 );
    Expr literal, named, first, second;
    {
        const std::string_view text = "18446744073709551616:ignored";
        std::string decimal( text.substr( 0, text.find( ':' ) ) );
        std::string name = "transient_symbol";

        literal = f.ctx.bv_val( decimal.c_str(), 128 );
        named = f.ctx.named( name.c_str(), sort );
        first = f.ctx.fresh( name.c_str(), sort );
        second = f.ctx.fresh( name.c_str(), sort );

        decimal.assign( decimal.size(), '0' );
        name.assign( name.size(), 'x' );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = literal.numeral_string(),
        .expected = "18446744073709551616",
    } );
    SYMSALA_CHECK( named.identical( f.ctx.named( "transient_symbol", sort ) ) );
    SYMSALA_CHECK( first.str().starts_with( "transient_symbol" ) );
    SYMSALA_CHECK( second.str().starts_with( "transient_symbol" ) );
    SYMSALA_CHECK( !first.identical( second ) );
}

SYMSALA_TEST( text_arguments_distinguish_empty_strings_from_null_pointers )
{
    ExprHelpersFixture f;
    const auto sort = f.ctx.bv_sort( 8 );

    SYMSALA_CHECK_THROWS_AS( exc::Assert, f.ctx.bv_val( nullptr, 8 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, f.ctx.named( nullptr, sort ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, f.ctx.fresh( nullptr, sort ) );

    SYMSALA_CHECK( f.ctx.named( "", sort ).identical( f.ctx.named( "", sort ) ) );
    SYMSALA_CHECK( !f.ctx.fresh( "", sort ).identical( f.ctx.fresh( "", sort ) ) );
}

SYMSALA_TEST( expression_display )
{
    ExprHelpersFixture f;

    SYMSALA_CHECK_EQUAL( {
        .actual = f.ctx.TRUE.str(),
        .expected = "true",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.ctx.FALSE.str(),
        .expected = "false",
    } );

    const auto value = f.ctx.named( "value", f.ctx.bv_sort( 8 ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = value.str(),
        .expected = "value",
    } );

    const auto rendered = ( value + f.bv( 1 ) ).str();
    SYMSALA_CHECK( rendered.find( "bvadd" ) != std::string::npos );
    SYMSALA_CHECK( rendered.find( "value" ) != std::string::npos );
    SYMSALA_CHECK_THROWS_AS( exc::Error, Expr{}.str() );
}

SYMSALA_TEST( arithmetic_operators )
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

SYMSALA_TEST( division_and_remainder )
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

SYMSALA_TEST( signed_comparison_defaults )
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

SYMSALA_TEST( named_bitvector_ops )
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

SYMSALA_TEST( bitwise_ops_and_shifts )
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

SYMSALA_TEST( boolean_operators )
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

SYMSALA_TEST( equality_and_identity )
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
    SYMSALA_CHECK( !a.identical( other.terms().bv_zero( 8 ) ) );
}

SYMSALA_TEST( ite_arrays_and_concat )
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

SYMSALA_TEST( extensions_and_extraction )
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

SYMSALA_TEST( adjacent_extracts_reconstruct_words )
{
    ExprHelpersFixture f;

    for ( const u32 bits : { 2u, 8u, 32u, 64u, 65u, 128u } )
    {
        const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( bits ) );
        const auto split = bits / 2;
        const auto high = word.extract( bits - 1, split );
        const auto low = word.extract( split - 1, 0 );
        const auto joined = concat( high, low );
        SYMSALA_CHECK( joined.identical( word ) );
        f.check( {
            .actual = joined,
            .expected = f.ctx.make( Expr::Op::Concat, high, low )
        } );

        if ( bits >= 8 )
        {
            const auto upper = word.extract( bits - 2, 4 );
            const auto lower = word.extract( 3, 1 );
            const auto partial = concat( upper, lower );
            SYMSALA_CHECK( partial.identical( word.extract( bits - 2, 1 ) ) );
            f.check( {
                .actual = partial,
                .expected = f.ctx.make( Expr::Op::Concat, upper, lower )
            } );
        }
    }
}

SYMSALA_TEST( extraction_preserves_full_and_nested_slices )
{
    BackendFaultFixture f;

    const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 128 ) );
    const auto middle = word.extract( 119, 8 );
    const auto nested = middle.extract( 63, 0 );
    SYMSALA_CHECK( nested.identical( word.extract( 71, 8 ) ) );
    const auto high = word.extract( 127, 64 );
    const auto low = word.extract( 63, 0 );
    f.faults.stage = QueryStage::Make;
    SYMSALA_CHECK( word.extract( 127, 0 ).identical( word ) );
    SYMSALA_CHECK( concat( high, low ).identical( word ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.stage,
        .expected = QueryStage::Make
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error, word.extract( 128, 0 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, middle.extract( 63, 64 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.TRUE.extract( 0, 0 ) );
}

SYMSALA_TEST( concat_does_not_join_unrelated_or_nonadjacent_slices )
{
    ExprHelpersFixture f;

    const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 16 ) );
    const auto other = f.ctx.fresh( "other", f.ctx.bv_sort( 16 ) );
    const std::array cases = {
        std::pair{ word.extract( 15, 8 ), other.extract( 7, 0 ) },
        std::pair{ word.extract( 7, 0 ), word.extract( 15, 8 ) },
        std::pair{ word.extract( 15, 8 ), word.extract( 3, 0 ) },
        std::pair{ word.extract( 15, 4 ), word.extract( 7, 0 ) }
    };
    for ( const auto &[ high, low ] : cases )
    {
        const auto joined = concat( high, low );
        SYMSALA_CHECK_EQUAL( {
            .actual = joined.op(),
            .expected = Expr::Op::Concat
        } );
        f.check( {
            .actual = joined,
            .expected = f.ctx.make( Expr::Op::Concat, high, low )
        } );
    }

    smt::Context foreign( smt::ProviderKind::Z3 );
    const auto foreign_word = foreign.terms().fresh( "word", foreign.terms().bv_sort( 16 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        concat( word.extract( 15, 8 ), foreign_word.extract( 7, 0 ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, concat( f.ctx.TRUE, f.ctx.FALSE ) );
}

SYMSALA_TEST( invalid_contexts_and_sorts )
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

SYMSALA_TEST( floating_validation )
{
    ExprHelpersFixture f;

    const auto target = f.ctx.fp_sort( 8, 24 );
    const auto bits = f.bv( 0x3f800000, 32 );

    SYMSALA_CHECK( fp_from_bits( bits, target ).is_fp() );
    SYMSALA_CHECK( bv_to_fp( bits, target, true ).is_fp() );
    SYMSALA_CHECK( bv_to_fp( bits, target, false ).is_fp() );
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
