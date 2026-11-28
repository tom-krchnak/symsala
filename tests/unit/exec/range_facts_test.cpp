#include "fixture/range_facts.hpp"
#include "fixture/query_failure.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

namespace ranges = exec::query_ranges;

SYMSALA_TEST( scaled_division_equivalence )
{
    const std::array widths = { 4u, 5u, 8u };
    const std::array divisors = { 2u, 3u };
    const std::array scales = { 1u, 2u };
    const std::array corrections = { false, true };
    const std::array polarities = { false, true };

    for_subtests( combinations( widths, divisors, scales, corrections, polarities ),
        [ & ]( u32 bits, u32 divisor, u32 scale, bool correction, bool negated )
    {
        RangeFactsFixture f;

        const auto x = f.symbol( bits );
        const auto p = f.symbol( bits );
        const auto offset = f.bv( 5, bits );
        const auto numerator = correction ? x + offset : x;
        const auto d = f.bv( divisor, bits );
        const auto k = f.bv( scale, bits );
        auto left = f.bv( divisor * scale, bits ) * sdiv( numerator, d ) * p;
        if ( correction )
            left = left + ( f.bv( 0, bits ) - k * offset ).simplify() * p;
        const auto right = p * x * k;
        const auto equality = left == right;
        const auto original = negated ? !equality : equality;
        const auto normalized = ranges::normalize_div_eq( original );

        SYMSALA_CHECK( !original.identical( normalized ) );
        f.check_equivalent( {
            .actual = original,
            .expected = normalized,
        } );
        const auto swapped = right == left;
        const auto swapped_normal = ranges::normalize_div_eq( swapped );
        SYMSALA_CHECK( !swapped.identical( swapped_normal ) );
        f.check_equivalent( {
            .actual = swapped,
            .expected = swapped_normal,
        } );
    } );
}

SYMSALA_TEST( modular_zero_factors )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 4 );
    const auto p = f.symbol( 4 );
    const auto divisor = f.bv( 2, 4 );
    const auto condition = f.bv( 4, 4 ) * sdiv( x, divisor ) * p == f.bv( 2, 4 ) * x * p;
    const auto normalized = ranges::normalize_div_eq( condition );
    const std::array assumptions = { x == f.bv( 3, 4 ), p == f.bv( 8, 4 ) };

    f.check_equivalent( {
        .actual = condition,
        .expected = normalized,
    } );
    f.check_equivalent( {
        .actual = normalized,
        .expected = f.ctx.TRUE,
    }, assumptions );
    f.check_equivalent( {
        .actual = srem( x, divisor ) == f.bv( 0, 4 ),
        .expected = f.ctx.FALSE,
    }, assumptions );
}

SYMSALA_TEST( factor_multiplicity )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 4 );
    const auto p = f.symbol( 4 );
    const auto q = f.symbol( 4 );
    const auto two = f.bv( 2, 4 );
    const auto left = two * sdiv( x, two ) * p * p;
    const auto condition = left == p * x * p;
    const auto mismatched = left == p * x * q;
    const auto normalized = ranges::normalize_div_eq( condition );

    SYMSALA_CHECK( !condition.identical( normalized ) );
    f.check_equivalent( {
        .actual = condition,
        .expected = normalized,
    } );
    SYMSALA_CHECK( ranges::normalize_div_eq( mismatched )
        .identical( mismatched ) );
}

SYMSALA_TEST( wide_signed_values )
{
    const std::array widths = { 16u, 32u, 64u };
    const std::array offsets = { u64( 0 ), u64( 5 ), ~u64( 0 ) };

    for_subtests( combinations( widths, offsets ),
        [ & ]( u32 bits, u64 offset )
    {
        RangeFactsFixture f;

        const auto x = f.symbol( bits );
        const auto p = f.symbol( bits );
        const auto d = f.bv( 3, bits );
        const auto numerator = x + f.bv( offset, bits );
        const auto correction = ( f.bv( 0, bits ) - f.bv( 2, bits )
            * f.bv( offset, bits ) ).simplify();
        const auto condition = f.bv( 6, bits ) * sdiv( numerator, d ) * p
            + correction * p == f.bv( 2, bits ) * x * p;
        const auto normalized = ranges::normalize_div_eq( condition );
        const std::array values = { u64( 0 ), u64( 3 ), ~u64( 0 ),
            u64( 1 ) << ( bits - 1 ), ( u64( 1 ) << ( bits - 1 ) ) - 1 };

        SYMSALA_CHECK( !condition.identical( normalized ) );
        for_subtests( combinations( values ),
            [ & ]( u64 value )
        {
            const std::array assumptions = { x == f.bv( value, bits ) };
            f.check_equivalent( {
                .actual = condition,
                .expected = normalized,
            }, assumptions );
        } );
    } );
}

SYMSALA_TEST( rejected_rewrites )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 8 );
    const auto y = f.symbol( 8 );
    const auto p = f.symbol( 8 );
    const auto two = f.bv( 2, 8 );
    const std::array conditions =
    {
        x == y,
        two * udiv( x, two ) == x,
        two * sdiv( x, f.bv( 0, 8 ) ) == x,
        two * sdiv( x, f.bv( 1, 8 ) ) == x,
        two * sdiv( x, f.bv( 0xff, 8 ) ) == x,
        f.bv( 3, 8 ) * sdiv( x, two ) == x,
        two * sdiv( x, two ) == two * x,
        two * sdiv( x, two ) * p == x * y,
        two * sdiv( x, two ) < x,
        ( two * sdiv( x, two ) == x ) || ( x == y ),
    };

    for_subtests( combinations( conditions ),
        [ & ]( const Expr &condition )
    {
        SYMSALA_CHECK( ranges::normalize_div_eq( condition )
            .identical( condition ) );
    } );

    const auto wide = f.symbol( 128 );
    const auto divisor = f.bv( 2, 128 );
    const auto condition = divisor * sdiv( wide, divisor ) == wide;
    SYMSALA_CHECK( ranges::normalize_div_eq( condition )
        .identical( condition ) );
}

SYMSALA_TEST( product_matching_bounds )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 8 );
    const auto p = f.symbol( 8 );
    const auto two = f.bv( 2, 8 );
    auto left = two * sdiv( x, two );
    auto right = x;
    for ( u32 i = 0; i < 17; ++i )
    {
        left = left * p;
        right = right * p;
    }
    const auto condition = left == right;

    SYMSALA_CHECK( ranges::normalize_div_eq( condition )
        .identical( condition ) );
}

SYMSALA_TEST( square_bound_relations )
{
    const std::array operations = { Expr::Op::Slt, Expr::Op::Sle,
        Expr::Op::Sgt, Expr::Op::Sge };
    const std::array negations = { false, true };

    for_subtests( combinations( operations, negations ),
        [ & ]( Expr::Op op, bool negated )
    {
        RangeFactsFixture f;

        const auto x = f.symbol( 8 );
        const auto extended = sext( x, 24 );
        const auto square = extended * extended;
        const auto limit = f.bv( 100, 32 );
        const bool reverse = ( op == Expr::Op::Sgt || op == Expr::Op::Sge ) != negated;
        auto condition = f.ctx.make( op, reverse
            ? limit : square, reverse ? square : limit );

        if ( negated )
            condition = !condition;

        const auto bounds = ranges::square_bounds( condition );

        SYMSALA_CHECK( bounds );
        const bool strict = negated
            ? op == Expr::Op::Sle || op == Expr::Op::Sge
            : op == Expr::Op::Slt || op == Expr::Op::Sgt;

        SYMSALA_CHECK( bounds->variable.identical( x ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = bounds->lower,
            .expected = strict ? -9 : -10,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bounds->upper,
            .expected = strict ? 9 : 10,
        } );

        const auto facts = f.square_facts( condition );
        SYMSALA_CHECK_EQUAL( {
            .actual = facts.size(),
            .expected = 2u,
        } );
        f.check_implications( condition, facts );
    } );
}

SYMSALA_TEST( affine_square_bounds )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 4 );
    const auto y = f.symbol( 4 );
    const auto operand = sext( x, 28 ) + f.bv( 5, 32 );
    const auto square = operand * operand;
    const auto condition = square <= f.bv( 9, 32 );
    const auto bounds = ranges::square_bounds( condition );

    SYMSALA_CHECK( bounds );
    SYMSALA_CHECK_EQUAL( {
        .actual = bounds->lower,
        .expected = -8,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = bounds->upper,
        .expected = -2,
    } );
    f.check_implications( condition, f.square_facts( condition ) );
    const auto dynamic = square < sext( y, 28 ) + f.bv( 20, 32 );
    const auto dynamic_bounds = ranges::square_bounds( dynamic );
    SYMSALA_CHECK( dynamic_bounds );
    SYMSALA_CHECK_EQUAL( {
        .actual = dynamic_bounds->upper,
        .expected = 0,
    } );
    f.check_implications( dynamic, f.square_facts( dynamic ) );
}

SYMSALA_TEST( exact_square_edges )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 32 );
    const auto wide = sext( x, 32 );
    const auto condition = wide * wide < f.bv( u64( 1 ) << 62, 64 );
    const auto bounds = ranges::square_bounds( condition );

    SYMSALA_CHECK( bounds );
    SYMSALA_CHECK_EQUAL( {
        .actual = bounds->lower,
        .expected = -2147483647,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = bounds->upper,
        .expected = 2147483647,
    } );
    const auto small = f.symbol( 4 );
    const auto extended = sext( small, 28 );
    const auto zero = extended * extended <= f.bv( 0, 32 );
    const auto zero_bounds = ranges::square_bounds( zero );
    SYMSALA_CHECK( zero_bounds );
    SYMSALA_CHECK_EQUAL( {
        .actual = zero_bounds->lower,
        .expected = 0,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = zero_bounds->upper,
        .expected = 0,
    } );
    f.check_implications( zero, f.square_facts( zero ) );
}

SYMSALA_TEST( sign_extension_concat )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 4 );
    const auto sign = x.extract( 3, 3 );
    auto operand = x;
    for ( u32 i = 0; i < 12; ++i )
        operand = concat( sign, operand );
    // A flat concat is what native simplification exposes to the matcher.
    operand = operand.simplify();
    const auto condition = operand * operand < f.bv( 9, 16 );
    const auto bounds = ranges::square_bounds( condition );

    SYMSALA_CHECK( bounds );
    f.check_implications( condition, f.square_facts( condition ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = bounds->lower,
        .expected = -2,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = bounds->upper,
        .expected = 2,
    } );
}

SYMSALA_TEST( rejected_square_facts )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 8 );
    const auto y = f.symbol( 8 );
    const auto a = sext( x, 24 );
    const auto b = sext( y, 24 );
    const auto limit = f.bv( 100, 32 );
    const auto wrapped = sext( x + f.bv( 100, 8 ), 24 );
    const auto sum = a + b;
    const auto unsigned_extension = zext( x, 24 );
    const auto arbitrary_concat = concat( f.bv( 0, 24 ), x );

    const std::array conditions =
    {
        x * x < f.bv( 100, 8 ),
        a * b < limit,
        ult( a * a, limit ),
        wrapped * wrapped < limit,
        sum * sum < limit,
        unsigned_extension * unsigned_extension < limit,
        arbitrary_concat * arbitrary_concat < limit,
        a * a < f.bv( ~u64( 0 ), 32 ),
        ( a * a < limit ) || ( x == y ),
        implies( x == y, a * a < limit ),
        !( ( a * a < limit ) && ( x == y ) ),
    };

    for_subtests( combinations( conditions ),
        [ & ]( const Expr &condition )
    {
        SYMSALA_CHECK( f.square_facts( condition ).empty() );
    } );

    const auto raw = f.symbol( 64 );
    SYMSALA_CHECK( !ranges::square_bounds( raw * raw < f.bv( 100, 64 ) ) );
}

SYMSALA_TEST( search_and_raw_models )
{
    const std::array modes = { false, true };

    for_subtests( combinations( modes ),
        [ & ]( bool square )
    {
        QueryFailureFixture f;

        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        const auto two = f.ctx.bv_val( 2, 8 );
        const auto wide = sext( x, 24 );
        const auto original = square
            ? wide * wide <= f.ctx.bv_val( 9, 32 )
            : two * sdiv( x, two ) == x;
        const std::array assumptions = { original };
        const std::array values = { x };
        f.faults.stage = QueryStage::Make;

        SYMSALA_CHECK( f.queries.get_value( x, assumptions ).has_value() );
        SYMSALA_CHECK( f.queries.get_values( values, assumptions ).has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.stage,
            .expected = QueryStage::Make,
        } );

        const auto result = f.queries.may_be_true( f.ctx.TRUE, assumptions );
        f.check_failure( result, exec::QueryFailureKind::Failure );
        SYMSALA_CHECK( assumptions[ 0 ].identical( original ) );
        f.check_recovered();
    } );
}

SYMSALA_TEST( bounded_fact_traversal )
{
    RangeFactsFixture f;

    const auto x = f.symbol( 4 );
    const auto wide = sext( x, 28 );
    const auto guard = wide * wide < f.bv( 9, 32 );
    auto deep = guard;
    for ( u32 i = 0; i < 10; ++i )
        deep = f.ctx.make( Expr::Op::And, deep, f.ctx.TRUE );
    SYMSALA_CHECK( f.square_facts( deep ).empty() );
    const std::vector< Expr > repeated( 100, guard );
    const auto facts = f.square_facts( f.ctx.make( Expr::Op::And, repeated ) );
    SYMSALA_CHECK( !facts.empty() );
    SYMSALA_CHECK( facts.size() <= 128 );

    auto operand = wide;
    for ( u32 i = 0; i < 40; ++i )
        operand = operand + f.bv( 0, 32 );

    SYMSALA_CHECK( !ranges::square_bounds(
        operand * operand < f.bv( 9, 32 ) ) );
}

SYMSALA_TEST( rejected_queries_allocate_no_terms )
{
    QueryFailureFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 32 ) );
    const auto condition = x * x < f.ctx.bv_val( 100, 32 );
    f.faults.stage = QueryStage::Make;

    SYMSALA_CHECK( ranges::normalize_div_eq( condition )
        .identical( condition ) );

    unsigned emitted = 0;
    ranges::for_square_facts( condition,
        [ & ]( const Expr & ) { ++emitted; } );

    SYMSALA_CHECK_EQUAL( {
        .actual = emitted,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.stage,
        .expected = QueryStage::Make,
    } );
}

} // namespace sala::sym::test
