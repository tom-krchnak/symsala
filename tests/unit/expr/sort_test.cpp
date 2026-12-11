#include "fixture/combinations.hpp"
#include "expr/fixture/helpers.hpp"

#include <limits>


namespace sala::sym::test
{

// Large dimensions below are metadata only: do not create backend expressions from them.
SYMSALA_TEST( floating_sort_metadata_preserves_u32_dimensions )
{
    constexpr u32 boundary = 1u << 16;
    constexpr u32 maximum = std::numeric_limits< u32 >::max();
    const std::array exponents = { 2u, 8u, boundary - 1, boundary,
        boundary + 2, maximum - 2 };
    const std::array significands = { 2u, 24u, boundary - 1, boundary,
        boundary + 2, maximum - 2 };
    ExprHelpersFixture f;

    for_subtests( combinations( exponents, significands ),
        [ & ]( const u32 exponent, const u32 significand )
    {
        if ( exponent > maximum - significand )
        {
            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.ctx.fp_sort( exponent, significand ) );
            return;
        }

        const auto sort = f.ctx.fp_sort( exponent, significand );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.kind(),
            .expected = Expr::Kind::Float
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &sort.ctx(),
            .expected = &f.ctx
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.width(),
            .expected = exponent + significand
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.exponent_width(),
            .expected = exponent
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.significand_width(),
            .expected = significand
        } );
        const auto copy = sort;
        SYMSALA_CHECK_EQUAL( {
            .actual = copy,
            .expected = f.ctx.fp_sort( exponent, significand )
        } );
    } );
}

SYMSALA_TEST( array_sort_metadata_preserves_u32_dimensions )
{
    constexpr u32 boundary = 1u << 16;
    constexpr u32 maximum = std::numeric_limits< u32 >::max();
    const std::array index_widths = { 1u, 64u, boundary - 1,
        boundary, boundary + 1, maximum };
    const std::array element_widths = { 0u, 1u, 8u, boundary + 1, maximum };

    ExprHelpersFixture f;

    for_subtests( combinations( index_widths, element_widths ),
        [ & ]( const u32 index_width, const u32 element_width )
    {
        const auto element = element_width == 0
            ? f.ctx.bool_sort()
            : f.ctx.bv_sort( element_width );
        const auto sort = f.ctx.array_sort( f.ctx.bv_sort( index_width ), element );

        SYMSALA_CHECK_EQUAL( {
            .actual = sort.kind(),
            .expected = Expr::Kind::Array
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &sort.ctx(),
            .expected = &f.ctx
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.index_width(),
            .expected = index_width
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.elem_kind(),
            .expected = element.kind()
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sort.elem_width(),
            .expected = element_width
        } );

        const auto copy = sort;
        SYMSALA_CHECK_EQUAL( {
            .actual = copy,
            .expected = f.ctx.array_sort( f.ctx.bv_sort( index_width ), element )
        } );
    } );
}

SYMSALA_TEST( sort_equality_does_not_alias_truncated_dimensions )
{
    ExprHelpersFixture f;
    const auto narrow_exponent = f.ctx.fp_sort( 2, 65538 );
    const auto wide_exponent = f.ctx.fp_sort( 65538, 2 );

    SYMSALA_CHECK_EQUAL( {
        .actual = narrow_exponent.width(),
        .expected = wide_exponent.width()
    } );
    SYMSALA_CHECK( narrow_exponent != wide_exponent );

    const auto narrow_index = f.ctx.array_sort( f.ctx.bv_sort( 1 ), f.ctx.bv_sort( 8 ) );
    const auto wide_index = f.ctx.array_sort( f.ctx.bv_sort( 65537 ), f.ctx.bv_sort( 8 ) );
    SYMSALA_CHECK( narrow_index != wide_index );

    ExprHelpersFixture other;
    SYMSALA_CHECK( wide_exponent != other.ctx.fp_sort( 65538, 2 ) );
    SYMSALA_CHECK( wide_index != other.ctx.array_sort(
        other.ctx.bv_sort( 65537 ), other.ctx.bv_sort( 8 ) ) );
}

SYMSALA_TEST( sort_factories_preserve_validation_and_owner_guards )
{
    constexpr u32 maximum = std::numeric_limits< u32 >::max();
    const std::array invalid_widths = { 0u, 1u };
    ExprHelpersFixture f;
    ExprHelpersFixture other;

    for_subtests( combinations( invalid_widths ), [ & ]( const u32 invalid )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.fp_sort( invalid, 2 ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.fp_sort( 2, invalid ) );
    } );

    SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.fp_sort( maximum, 2 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.fp_sort( 2, maximum ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.bv_sort( 0 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.array_sort( f.ctx.bool_sort(), f.ctx.bv_sort( 8 ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.array_sort( f.ctx.bv_sort( 32 ), f.ctx.fp_sort( 8, 24 ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.array_sort( other.ctx.bv_sort( 65537 ), f.ctx.bool_sort() ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.ctx.array_sort( f.ctx.bv_sort( 65537 ), other.ctx.bv_sort( 8 ) ) );

    const auto floating = f.ctx.fp_sort( 65538, 2 );
    const auto array = f.ctx.array_sort( f.ctx.bv_sort( 65537 ), f.ctx.bool_sort() );
    SYMSALA_CHECK_THROWS_AS( exc::Error, floating.index_width() );
    SYMSALA_CHECK_THROWS_AS( exc::Error, array.exponent_width() );
    SYMSALA_CHECK_THROWS_AS( exc::Error, array.significand_width() );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.ctx.bool_sort().width() );
}

SYMSALA_TEST( ordinary_array_sorts_still_round_trip_through_the_backend )
{
    const std::array index_widths = { 1u, 8u, 32u, 64u };
    const std::array element_widths = { 0u, 8u, 32u };
    ExprHelpersFixture f;

    for_subtests( combinations( index_widths, element_widths ),
        [ & ]( const u32 index_width, const u32 element_width )
    {
        const auto element = element_width == 0
            ? f.ctx.bool_sort()
            : f.ctx.bv_sort( element_width );
        const auto sort = f.ctx.array_sort( f.ctx.bv_sort( index_width ), element );
        const auto array = f.ctx.fresh( "array", sort );

        SYMSALA_CHECK_EQUAL( {
            .actual = array.sort(),
            .expected = sort
        } );
    } );
}

} // namespace sala::sym::test
