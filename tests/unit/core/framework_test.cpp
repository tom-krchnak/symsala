#include "framework.hpp"
#include "fixture/framework.hpp"
#include "fixture/helpers.hpp"
#include "utils/string.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( direct_case_count )
{
    FrameworkFixture f;

    subtest( "direct", [] {} );

    f.check_counts( {
        .passed = 1,
        .failed = 0,
    } );
}

SYMSALA_TEST( direct_failure )
{
    FrameworkFixture f;

    subtest( "direct_failure", [] { throw std::runtime_error( "broken" ); } );

    f.check_counts( {
        .passed = 0,
        .failed = 1,
    } );
    SYMSALA_CHECK( util::contains( f.errors.str(),
        "direct_failure / direct_failure: broken" ) );
}

SYMSALA_TEST( parameter_case_count )
{
    FrameworkFixture f;

    subtest( "parameterized", []
    {
        subtest( "first", [] {} );
        subtest( "second", [] {} );
    } );

    f.check_counts( {
        .passed = 2,
        .failed = 0,
    } );
}

SYMSALA_TEST( failed_parameter_wrapper )
{
    FrameworkFixture f;

    subtest( "parameterized", []
    {
        subtest( "bad_parameter", [] { throw std::runtime_error( "bad" ); } );
    } );

    f.check_counts( {
        .passed = 0,
        .failed = 1,
    } );
    SYMSALA_CHECK( util::contains( f.errors.str(),
        "parameterized / bad_parameter: bad" ) );
}

SYMSALA_TEST( failure_after_parameter )
{
    FrameworkFixture f;

    subtest( "wrapper", []
    {
        subtest( "parameter", [] {} );
        throw std::runtime_error( "wrapper failed" );
    } );

    f.check_counts( {
        .passed = 1,
        .failed = 1,
    } );
    SYMSALA_CHECK( util::contains( f.errors.str(),
        "failure_after_parameter"
        " / wrapper: wrapper failed" ) );
}

SYMSALA_TEST( pointer_width_cases )
{
    FrameworkFixture f;

    std::vector< u32 > widths;

    for_pointer_widths( [ & ]( u32 bits ) { widths.push_back( bits ); } );

    f.check_counts( {
        .passed = 2,
        .failed = 0,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = widths,
        .expected = std::vector< u32 >{ 32, 64 },
    } );
}

SYMSALA_TEST( configured_statistics )
{
    const auto actual = statistics_count( 7 );

    if constexpr ( Statistics::enabled )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = actual,
            .expected = 7u,
        } );
    }
    else
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = actual,
            .expected = 0u,
        } );
    }
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics_count( 0 ),
        .expected = 0u,
    } );
}

SYMSALA_TEST( unevaluated_type_checks )
{
    using Pair = std::pair< int, int >;

    const Pair value{ 1, 2 };
    int evaluations = 0;
    const auto operation = [ & ]() -> int & { return ++evaluations; };

    SYMSALA_CHECK_TYPE( const Pair, value );
    SYMSALA_CHECK_TYPE( int, value.first );
    SYMSALA_CHECK_TYPE( const int &, ( value.first ) );
    SYMSALA_CHECK_TYPE( int &, operation() );
    SYMSALA_CHECK_TYPE( Pair, std::pair< int, int >{} );

    SYMSALA_CHECK_EQUAL( {
        .actual = evaluations,
        .expected = 0,
    } );
}

SYMSALA_TEST( throws_evaluates_once )
{
    int evaluations = 0;
    const auto operation = [ & ]
    {
        ++evaluations;
        throw std::logic_error( "expected" );
    };

    SYMSALA_CHECK_THROWS_AS( std::logic_error,
        operation() );

    SYMSALA_CHECK_EQUAL( {
        .actual = evaluations,
        .expected = 1,
    } );
}

SYMSALA_TEST( throws_type_validation )
{
    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        SYMSALA_CHECK_THROWS_AS( std::logic_error,
            (void) 0 ) );
    SYMSALA_CHECK_THROWS_AS( std::logic_error,
        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            throw std::logic_error( "wrong type" ) ) );
}

} // namespace sala::sym::test
