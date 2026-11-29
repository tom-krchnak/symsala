#include "fixture/floating.hpp"
#include "fixture/combinations.hpp"
#include "smt/error.hpp"
#include "exec/fixture/query_failure.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( sorts_and_rounding_modes )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto value = f.ctx.fresh( "fp", f.sort() );
        const auto nearest = f.ctx.rne();
        const auto zero = f.ctx.rtz();
        const auto mode = f.ctx.fresh( "rounding", f.ctx.rounding_sort() );

        SYMSALA_CHECK( value.is_fp() );
        SYMSALA_CHECK_EQUAL( {
            .actual = value.sort(),
            .expected = f.sort(),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = value.width(),
            .expected = format.width,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = value.sort().exponent_width(),
            .expected = format.exponent,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = value.sort().significand_width(),
            .expected = format.significand,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = nearest.sort(),
            .expected = f.ctx.rounding_sort(),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = zero.sort(),
            .expected = mode.sort(),
        } );
        SYMSALA_CHECK( !nearest.numeral_u64() );
        SYMSALA_CHECK( !f.one().simplify().numeral_u64() );
        f.check( {
            .actual = nearest != zero,
            .expected = f.ctx.TRUE,
        } );
        auto solver = f.solvers.create();
        solver.add( mode == zero );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.model().eval( mode ).sort(),
            .expected = f.ctx.rounding_sort(),
        } );
    } );
}

SYMSALA_TEST( bits_and_canonical_nan )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const std::array patterns = { u64( 0 ), format.sign(), u64( 1 ),
            format.one, format.infinity - 1, format.infinity, format.infinity | format.sign() };
        for_subtests( combinations( patterns ),
            [ & ]( u64 pattern )
        {
            f.check_bits( {
                .actual = f.fp( pattern ),
                .expected = f.bits( pattern ),
            } );
        } );

        const std::array payloads = { format.infinity | 1,
            format.quiet_nan() | 123, format.quiet_nan() | format.sign() | 456 };
        for_subtests( combinations( payloads ),
            [ & ]( u64 pattern )
        {
            const auto value = f.fp( pattern );
            f.check( {
                .actual = fp_is_nan( value ),
                .expected = f.ctx.TRUE,
            } );
            f.check_bits( {
                .actual = value,
                .expected = f.bits( format.quiet_nan() ),
            } );
        } );
    } );
}

SYMSALA_TEST( canonical_round_trips_preserve_fp_values )
{
    for_subtests( combinations( float_formats ), [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto value = f.ctx.fresh( "value", f.sort() );
        const auto encoded = fp_to_bits( value );
        const auto decoded = fp_from_bits( encoded, f.sort() );
        SYMSALA_CHECK( decoded.identical( value ) );
        SYMSALA_CHECK( fp_from_bits( encoded.simplify(), f.sort() ).identical( value ) );
        f.check( {
            .actual = decoded,
            .expected = f.ctx.make( Expr::Op::FpFromBits, encoded,
                format.exponent, format.significand )
        } );
        f.check_bits( {
            .actual = decoded,
            .expected = encoded
        } );
    } );
}

SYMSALA_TEST( round_trip_does_not_construct_a_backend_node )
{
    for_subtests( combinations( float_formats ), [ & ]( FloatFormat format )
    {
        QueryFailureFixture f;

        const auto sort = f.ctx.fp_sort( format.exponent, format.significand );
        const auto value = f.ctx.fresh( "value", sort );
        const auto encoded = fp_to_bits( value );
        f.faults.stage = QueryStage::Make;
        SYMSALA_CHECK( fp_from_bits( encoded, sort ).identical( value ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.stage,
            .expected = QueryStage::Make
        } );
        smt::Context other( smt::ProviderKind::Z3 );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            fp_from_bits( encoded, other.terms().fp_sort( format.exponent, format.significand ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error, fp_from_bits( f.ctx.TRUE, sort ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            fp_from_bits( f.ctx.bv_zero( format.width / 2 ), sort ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            fp_from_bits( encoded, f.ctx.bv_sort( format.width ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.stage,
            .expected = QueryStage::Make
        } );
    } );
}

SYMSALA_TEST( nan_round_trips_do_not_restore_raw_payloads )
{
    for_subtests( combinations( float_formats ), [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto value = f.ctx.fresh( "value", f.sort() );
        const auto raw = f.ctx.make( Expr::Op::FpToBits, value );
        const std::array payloads = { format.infinity | 1,
            format.quiet_nan() | 123, format.quiet_nan() | format.sign() | 456 };
        for ( const auto payload : payloads )
        {
            const auto encoded = ite( fp_is_nan( value ), f.bits( payload ), raw );
            const auto decoded = fp_from_bits( encoded, f.sort() );
            SYMSALA_CHECK( decoded.identical( value ) );
            f.check( {
                .actual = decoded,
                .expected = f.ctx.make( Expr::Op::FpFromBits, encoded,
                    format.exponent, format.significand )
            } );
            f.check( {
                .actual = ite( fp_is_nan( value ), encoded, f.bits( payload ) ),
                .expected = f.bits( payload )
            } );
            f.check_bits( {
                .actual = fp_from_bits( fp_to_bits( f.fp( payload ) ), f.sort() ),
                .expected = f.bits( format.quiet_nan() )
            } );
        }

        for ( const auto pattern : { u64( 0 ), format.sign(), u64( 1 ),
                format.sign() | 1, format.one, format.infinity - 1,
                format.infinity, format.infinity | format.sign() } )
        {
            f.check_bits( {
                .actual = fp_from_bits( fp_to_bits( f.fp( pattern ) ), f.sort() ),
                .expected = f.bits( pattern )
            } );
        }
    } );
}

SYMSALA_TEST( fp_round_trip_requires_the_matching_nan_guard_and_format )
{
    for_subtests( combinations( float_formats ), [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto value = f.ctx.fresh( "value", f.sort() );
        const auto other = f.ctx.fresh( "other", f.sort() );
        const auto raw = f.ctx.make( Expr::Op::FpToBits, value );
        const auto guard = f.ctx.fresh( "guard", f.ctx.bool_sort() );
        const auto nan = f.bits( format.quiet_nan() );
        const std::array invalid = {
            raw,
            ite( guard, nan, raw ),
            ite( fp_is_nan( other ), nan, raw ),
            ite( fp_is_nan( value ), f.bits( format.one ), raw ),
            ite( fp_is_nan( value ), f.bits( format.infinity ), raw ),
            ite( fp_is_nan( value ), f.ctx.fresh( "bits", f.ctx.bv_sort( format.width ) ), raw ),
            ite( fp_is_nan( value ), nan,
                f.ctx.make( Expr::Op::FpToBits, other ) )
        };
        for ( const auto &bits : invalid )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = fp_from_bits( bits, f.sort() ).op(),
                .expected = Expr::Op::FpFromBits
            } );
        }

        const auto custom = f.ctx.fp_sort( 16, format.width - 16 );
        const auto decoded = fp_from_bits( fp_to_bits( value ), custom );
        SYMSALA_CHECK_EQUAL( {
            .actual = decoded.sort(),
            .expected = custom
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = decoded.op(),
            .expected = Expr::Op::FpFromBits
        } );
        const auto custom_value = f.ctx.fresh( "custom", custom );
        const auto custom_bits = ite( fp_is_nan( custom_value ), nan,
            f.ctx.make( Expr::Op::FpToBits, custom_value ) );
        const auto reinterpreted = fp_from_bits( custom_bits, f.sort() );
        SYMSALA_CHECK_EQUAL( {
            .actual = reinterpreted.sort(),
            .expected = f.sort()
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = reinterpreted.op(),
            .expected = Expr::Op::FpFromBits
        } );
    } );
}

SYMSALA_TEST( arithmetic )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto one = f.one();
        const auto two = f.two();
        const auto half = f.half();
        const auto one_half = format.one + format.fraction( format.significand - 2 );
        const auto three = one_half + format.fraction( format.significand - 1 );

        f.check_bits( {
            .actual = one + half,
            .expected = f.bits( one_half ),
        } );
        f.check_bits( {
            .actual = one - two,
            .expected = f.bits( format.one | format.sign() ),
        } );
        f.check_bits( {
            .actual = f.fp( one_half ) * two,
            .expected = f.bits( three ),
        } );
        f.check_bits( {
            .actual = f.fp( three ) / two,
            .expected = f.bits( one_half ),
        } );
        f.check_bits( {
            .actual = one / f.fp( 0 ),
            .expected = f.bits( format.infinity ),
        } );
        f.check_bits( {
            .actual = f.fp( 0 ) / f.fp( 0 ),
            .expected = f.bits( format.quiet_nan() ),
        } );
        f.check_bits( {
            .actual = f.fp( format.infinity ) - f.fp( format.infinity ),
            .expected = f.bits( format.quiet_nan() ),
        } );
        f.check_bits( {
            .actual = f.fp( format.sign() ) * one,
            .expected = f.bits( format.sign() ),
        } );
        f.check_bits( {
            .actual = f.fp( 1 ) / two,
            .expected = f.bits( 0 ),
        } );
        f.check_bits( {
            .actual = f.fp( format.infinity - 1 ) * two,
            .expected = f.bits( format.infinity ),
        } );
    } );
}

SYMSALA_TEST( comparisons )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto one = f.one();
        const auto two = f.two();
        const auto zero = f.fp( 0 );
        const auto negative_zero = f.fp( format.sign() );
        const auto nan = f.fp( format.quiet_nan() );

        f.check( {
            .actual = fp_eq( zero, negative_zero ),
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = zero == negative_zero,
            .expected = f.ctx.FALSE,
        } );
        f.check( {
            .actual = fp_eq( nan, nan ),
            .expected = f.ctx.FALSE,
        } );
        f.check( {
            .actual = nan == nan,
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = fp_lt( one, two ),
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = fp_le( one, one ),
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = fp_gt( two, one ),
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = fp_ge( two, two ),
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = one < two,
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = one <= one,
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = two > one,
            .expected = f.ctx.TRUE,
        } );
        f.check( {
            .actual = two >= two,
            .expected = f.ctx.TRUE,
        } );
        const std::array predicates = { fp_eq, fp_lt, fp_le, fp_gt, fp_ge };
        for_subtests( combinations( predicates ),
            [ & ]( auto predicate )
        {
            f.check( {
                .actual = predicate( nan, one ),
                .expected = f.ctx.FALSE,
            } );
            f.check( {
                .actual = predicate( one, nan ),
                .expected = f.ctx.FALSE,
            } );
        } );
    } );
}

SYMSALA_TEST( explicit_rounding )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto bias = ( u64( 1 ) << ( format.exponent - 1 ) ) - 1;
        const auto delta_bits = ( ( bias + 1 - format.significand )
            << ( format.significand - 1 ) ) | format.fraction( format.significand - 2 );
        const auto delta = f.fp( delta_bits );
        const auto nearest = f.ctx.make( Expr::Op::FpAdd, f.ctx.rne(), f.one(), delta );
        const auto truncated = f.ctx.make( Expr::Op::FpAdd, f.ctx.rtz(), f.one(), delta );

        f.check_bits( {
            .actual = nearest,
            .expected = f.bits( format.one + 2 ),
        } );
        f.check_bits( {
            .actual = truncated,
            .expected = f.bits( format.one + 1 ),
        } );
        f.check_bits( {
            .actual = f.one() + delta,
            .expected = f.bits( format.one + 2 ),
        } );
        const std::array signs = { u64( 0 ), format.sign() };
        for_subtests( combinations( signs ),
            [ & ]( u64 sign )
        {
            const auto one_half = f.fp( sign | ( format.one
                + format.fraction( format.significand - 2 ) ) );
            const auto rounded = f.ctx.make( Expr::Op::FpRound, f.ctx.rne(), one_half );
            const auto integral = f.ctx.make( Expr::Op::FpRound, one_half );
            f.check_bits( {
                .actual = rounded,
                .expected = fp_to_bits( f.two() ) | f.bits( sign ),
            } );
            f.check_bits( {
                .actual = integral,
                .expected = f.bits( format.one | sign ),
            } );
        } );
    } );
}

SYMSALA_TEST( rounded_operations )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto p = format.significand;
        const auto unit = format.fraction( p - 1 );
        const auto one_half = format.one + format.fraction( p - 2 );
        const auto bias = ( u64( 1 ) << ( format.exponent - 1 ) ) - 1;
        const auto delta = ( ( bias + 1 - p ) << ( p - 1 ) ) | format.fraction( p - 2 );
        const auto tiny = format.one - ( p + 2 ) * unit;
        const auto ten = format.one + 3 * unit + format.fraction( p - 3 );
        const u64 tenth = format.width == 32 ? 0x3dcccccd : 0x3fb999999999999a;
        struct Case
        {
            std::string_view name;
            Expr::Op op;
            Expr left;
            Expr right;
            u64 nearest;
            u64 truncated;
        };
        const std::array cases =
        {
            Case{ "add", Expr::Op::FpAdd, f.one(), f.fp( delta ),
                format.one + 2, format.one + 1 },
            Case{ "sub", Expr::Op::FpSub, f.one(), f.fp( tiny ),
                format.one, format.one - 1 },
            Case{ "mul", Expr::Op::FpMul, f.fp( one_half ), f.fp( format.one + 1 ),
                one_half + 2, one_half + 1 },
            Case{ "div", Expr::Op::FpDiv, f.one(), f.fp( ten ), tenth, tenth - 1 },
        };

        for_subtests( combinations( cases ),
            [ & ]( const Case &entry )
        {
            const auto nearest = f.ctx.make( entry.op, f.ctx.rne(), entry.left, entry.right );
            const auto truncated = f.ctx.make( entry.op, f.ctx.rtz(), entry.left, entry.right );
            const auto implicit = f.ctx.make( entry.op, entry.left, entry.right );

            f.check_bits( {
                .actual = nearest,
                .expected = f.bits( entry.nearest ),
            } );
            f.check_bits( {
                .actual = truncated,
                .expected = f.bits( entry.truncated ),
            } );
            f.check_bits( {
                .actual = implicit,
                .expected = f.bits( entry.nearest ),
            } );
        } );
    } );
}

SYMSALA_TEST( resizing )
{
    ExprHelpersFixture f;

    const auto single = f.ctx.fp_sort( 8, 24 );
    const auto wide = f.ctx.fp_sort( 11, 53 );
    const auto one_half = fp_from_bits( f.bv( 0x3fc00000, 32 ), single );
    const auto near_one = fp_from_bits( f.bv( 0x3ff0000030000000, 64 ), wide );
    const auto narrow = fp_convert( near_one, single );
    const auto truncated = f.ctx.make( Expr::Op::FpToFp, f.ctx.rtz(), near_one, 8, 24 );

    f.check( {
        .actual = fp_to_bits( fp_convert( one_half, wide ) ),
        .expected = f.bv( 0x3ff8000000000000, 64 ),
    } );
    f.check( {
        .actual = fp_to_bits( narrow ),
        .expected = f.bv( 0x3f800002, 32 ),
    } );
    f.check( {
        .actual = fp_to_bits( truncated ),
        .expected = f.bv( 0x3f800001, 32 ),
    } );
}

SYMSALA_TEST( integer_conversions )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto negative_three = bv_to_fp( f.bv( 0xfd ), f.sort(), true );
        const auto positive_255 = bv_to_fp( f.bv( 0xff ), f.sort(), false );
        const auto three_bits = format.one + format.fraction( format.significand - 1 )
            + format.fraction( format.significand - 2 );
        const auto one_half_bits = format.one + format.fraction( format.significand - 2 );
        const auto one_half = f.fp( one_half_bits );
        const auto negative_half = f.fp( one_half_bits | format.sign() );

        f.check_bits( {
            .actual = negative_three,
            .expected = f.bits( three_bits | format.sign() ),
        } );
        f.check_bits( {
            .actual = positive_255,
            .expected = f.bits( format.width == 32 ? 0x437f0000 : 0x406fe00000000000 ),
        } );
        f.check( {
            .actual = fp_to_bv( negative_half, 8, true ),
            .expected = f.bv( 0xff ),
        } );
        f.check( {
            .actual = fp_to_bv( one_half, 8, false ),
            .expected = f.bv( 1 ),
        } );
        f.check( {
            .actual = f.ctx.make( Expr::Op::FpToSBV, f.ctx.rne(), negative_half, 8 ),
            .expected = f.bv( 0xfe ),
        } );
        f.check( {
            .actual = f.ctx.make( Expr::Op::FpToUBV, f.ctx.rne(), one_half, 8 ),
            .expected = f.bv( 2 ),
        } );
    } );
}

SYMSALA_TEST( integer_rounding )
{
    const std::array signs = { false, true };

    for_subtests( combinations( float_formats, signs ),
        [ & ]( FloatFormat format, bool signed_input )
    {
        FloatingFixture f( format );

        const auto integer = f.ctx.bv_val( ( u64( 1 ) << format.significand ) + 3, 64 );
        const auto op = signed_input ? Expr::Op::FpFromSBV : Expr::Op::FpFromUBV;
        const auto rounded = f.ctx.make( op, f.ctx.rtz(), integer,
            format.exponent, format.significand );
        const auto base = format.one + ( u64( format.significand )
            << ( format.significand - 1 ) );

        f.check_bits( {
            .actual = bv_to_fp( integer, f.sort(), signed_input ),
            .expected = f.bits( base + 2 ),
        } );
        f.check_bits( {
            .actual = rounded,
            .expected = f.bits( base + 1 ),
        } );
    } );
}

SYMSALA_TEST( operation_tags )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto raw = f.ctx.fresh( "raw", f.ctx.bv_sort( format.width ) );
        const auto value = fp_from_bits( raw, f.sort() );
        const auto one = f.one();
        using Op = Expr::Op;
        const std::array terms =
        {
            std::pair{ value, Op::FpFromBits },
            std::pair{ value + one, Op::FpAdd },
            std::pair{ value - one, Op::FpSub },
            std::pair{ value * one, Op::FpMul },
            std::pair{ value / one, Op::FpDiv },
            std::pair{ fp_eq( value, one ), Op::FpEq },
            std::pair{ fp_lt( value, one ), Op::FpLt },
            std::pair{ fp_le( value, one ), Op::FpLe },
            std::pair{ fp_gt( value, one ), Op::FpGt },
            std::pair{ fp_ge( value, one ), Op::FpGe },
            std::pair{ fp_is_nan( value ), Op::FpIsNaN },
            std::pair{ f.ctx.make( Op::FpToBits, value ), Op::FpToBits },
            std::pair{ fp_convert( value, f.sort() ), Op::FpToFp },
            std::pair{ bv_to_fp( raw, f.sort(), true ), Op::FpFromSBV },
            std::pair{ bv_to_fp( raw, f.sort(), false ), Op::FpFromUBV },
            std::pair{ fp_to_bv( value, 16, true ), Op::FpToSBV },
            std::pair{ fp_to_bv( value, 16, false ), Op::FpToUBV },
            std::pair{ f.ctx.make( Op::FpRound, value ), Op::FpRound },
        };

        for_subtests( combinations( terms ),
            [ & ]( const auto &term )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = term.first.op(),
                .expected = term.second,
            } );
        } );
    } );
}

SYMSALA_TEST( custom_formats )
{
    ExprHelpersFixture f;

    const auto small = f.ctx.fp_sort( 3, 5 );
    const auto value = fp_from_bits( f.bv( 0x3a ), small );
    const auto unusual = fp_from_bits( f.bv( 0, 32 ), f.ctx.fp_sort( 16, 16 ) );
    const auto raw = f.ctx.make( Expr::Op::FpToBits, value );

    SYMSALA_CHECK_EQUAL( {
        .actual = value.sort(),
        .expected = small,
    } );
    f.check( {
        .actual = raw,
        .expected = f.bv( 0x3a ),
    } );
    SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
        fp_to_bits( value ) );
    SYMSALA_CHECK_THROWS_AS( smt::Unsupported,
        fp_to_bits( unusual ) );
}

SYMSALA_TEST( symbolic_solver )
{
    for_subtests( combinations( float_formats ),
        [ & ]( FloatFormat format )
    {
        FloatingFixture f( format );

        const auto raw = f.ctx.fresh( "raw", f.ctx.bv_sort( format.width ) );
        const auto value = fp_from_bits( raw, f.sort() );
        auto solver = f.solvers.create();
        solver.add( fp_eq( value, f.one() ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.model().eval( raw ).numeral_u64(),
            .expected = format.one,
        } );
        f.check_bits( {
            .actual = solver.model().eval( value ),
            .expected = f.bits( format.one ),
        } );
        solver.add( fp_is_nan( value + f.one() ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::UNSAT,
        } );
    } );
}

} // namespace sala::sym::test
