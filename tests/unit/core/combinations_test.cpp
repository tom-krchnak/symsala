#include "fixture/combinations.hpp"
#include "core/fixture/framework.hpp"
#include "utils/string.hpp"

#include <array>
#include <forward_list>
#include <string_view>
#include <vector>


namespace sala::sym::test
{

SYMSALA_TEST( product_order )
{
    const std::array numbers = { 1, 2 };
    const std::array modes = { false, true };
    const std::vector< std::string > names = { "a", "b" };
    const std::vector< std::string > expected =
        { "10a", "10b", "11a", "11b", "20a", "20b", "21a", "21b" };

    std::vector< std::string > actual;
    for ( const auto [number, mode, name] : combinations( numbers, modes, names ) )
        actual.push_back( std::to_string( number ) + std::to_string( mode ) + name );

    SYMSALA_CHECK_EQUAL( {
        .actual = actual,
        .expected = expected,
    } );
}

SYMSALA_TEST( borrowed_references )
{
    std::vector numbers = { 1, 2 };
    const int offsets[] = { 3, 4 };

    for ( auto [number, offset] : combinations( numbers, offsets ) )
        number += offset;

    const std::vector expected = { 8, 9 };
    SYMSALA_CHECK_EQUAL( {
        .actual = numbers,
        .expected = expected,
    } );
}

SYMSALA_TEST( owned_collections )
{
    const auto cases = combinations( std::vector< std::string >{ "a", "long string value" },
        std::array{ 1, 2 } );

    std::vector< std::string > actual;
    for ( const auto [name, number] : cases )
        actual.push_back( name + std::to_string( number ) );

    const std::vector< std::string > expected =
        { "a1", "a2", "long string value1", "long string value2" };
    SYMSALA_CHECK_EQUAL( {
        .actual = actual,
        .expected = expected,
    } );
}

SYMSALA_TEST( empty_dimensions )
{
    const std::array numbers = { 1, 2 };
    const std::vector< int > empty;

    unsigned count = 0;
    for ( auto values : combinations( numbers, empty ) )
    {
        (void)values;
        ++count;
    }
    for ( auto values : combinations( empty, numbers ) )
    {
        (void)values;
        ++count;
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = count,
        .expected = 0u,
    } );
}

SYMSALA_TEST( zero_dimensions )
{
    unsigned count = 0;

    for ( const auto values : combinations() )
    {
        SYMSALA_CHECK_TYPE( const std::tuple<>, values );
        ++count;
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = count,
        .expected = 1u,
    } );
}

SYMSALA_TEST( forward_ranges_and_duplicates )
{
    const std::forward_list numbers = { 1, 1, 2 };
    const std::array modes = { false, true };

    std::vector< int > actual;
    for ( const auto [number, mode] : combinations( numbers, modes ) )
        actual.push_back( 10 * number + mode );

    const std::vector expected = { 10, 11, 10, 11, 20, 21 };
    SYMSALA_CHECK_EQUAL( {
        .actual = actual,
        .expected = expected,
    } );
}

SYMSALA_TEST( lazy_iteration )
{
    auto cases = combinations( std::views::iota( 0, 1000000000 ), std::views::iota( 0 ) );

    unsigned count = 0;
    for ( const auto [first, second] : cases )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = first,
            .expected = 0,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = second,
            .expected = count,
        } );
        if ( ++count == 3 )
            break;
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = count,
        .expected = 3u,
    } );
}

SYMSALA_TEST( constexpr_iteration )
{
    constexpr auto count = []
    {
        const std::array numbers = { 1, 2 };
        const std::array modes = { false, true };
        unsigned result = 0;
        for ( const auto values : combinations( numbers, modes ) )
        {
            (void)values;
            ++result;
        }
        return result;
    }();

    SYMSALA_CHECK_EQUAL( {
        .actual = count,
        .expected = 4u,
    } );
}

SYMSALA_TEST( labels_and_failure_isolation )
{
    FrameworkFixture f;

    const std::array numbers = { 1, 2 };
    const std::array modes = { false, true };
    const std::vector< std::string_view > names = { "copy" };
    const auto parent = active_test;
    std::vector< std::string > labels;
    for_subtests( combinations( numbers, modes, names ),
        [ & ]( int number, bool mode, auto )
    {
        labels.push_back( active_test );
        if ( number == 1 && mode )
            throw std::runtime_error( "deliberate" );
    } );

    f.check_counts( { .passed = 3, .failed = 1 } );
    SYMSALA_CHECK_EQUAL( {
        .actual = active_test,
        .expected = parent,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = labels.size(),
        .expected = 4u,
    } );
    SYMSALA_CHECK( util::contains( labels[ 0 ], "(1, false, copy)" ) );
    SYMSALA_CHECK( util::contains( f.errors.str(), "(1, true, copy): deliberate" ) );
}

SYMSALA_TEST( record_and_enum_labels )
{
    FrameworkFixture f;

    enum class Mode : u8 { First, Second };
    struct Named { std::string_view name; };
    struct Opaque { unsigned value; };
    const std::array modes = { Mode::First, Mode::Second };
    const std::array names = { Named{ "copy" } };
    const std::array opaque = { Opaque{ 1 }, Opaque{ 2 } };
    std::vector< std::string > labels;

    for_subtests( combinations( modes, names, opaque ),
        [ & ]( Mode, const Named &, const Opaque & )
    {
        labels.push_back( active_test );
    } );

    f.check_counts( { .passed = 4, .failed = 0 } );
    SYMSALA_CHECK( util::contains( labels[ 0 ], "(0, copy, case 0)" ) );
    SYMSALA_CHECK( util::contains( labels[ 3 ], "(1, copy, case 3)" ) );
}

SYMSALA_TEST( invalid_expression_label )
{
    FrameworkFixture f;

    const std::array expressions = { Expr{} };
    std::string label;

    for_subtests( combinations( expressions ),
        [ & ]( const Expr & )
    {
        label = active_test;
    } );

    f.check_counts( { .passed = 1, .failed = 0 } );
    SYMSALA_CHECK( util::contains( label, "(<invalid>)" ) );
}

} // namespace sala::sym::test
