#include "framework.hpp"
#include "fixture/framework.hpp"
#include "fixture/helpers.hpp"
#include "utils/string.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( framework_counts_a_direct_registered_case )
{
    FrameworkFixture f;

    subtest( "direct", [] {} );

    f.check_counts( {
        .passed = 1,
        .failed = 0,
    } );
}

SYMSALA_TEST( framework_reports_a_direct_case_failure )
{
    FrameworkFixture f;

    subtest( "direct_failure", [] { throw std::runtime_error( "broken" ); } );

    f.check_counts( {
        .passed = 0,
        .failed = 1,
    } );
    SYMSALA_CHECK( util::contains( f.errors.str(),
        "framework_reports_a_direct_case_failure / direct_failure: broken" ) );
}

SYMSALA_TEST( framework_counts_parameter_cases_without_counting_the_wrapper )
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

SYMSALA_TEST( framework_does_not_report_a_failed_parameter_wrapper_as_passing )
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

SYMSALA_TEST( framework_preserves_a_wrapper_failure_after_a_passing_parameter )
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
        "framework_preserves_a_wrapper_failure_after_a_passing_parameter"
        " / wrapper: wrapper failed" ) );
}

SYMSALA_TEST( framework_pointer_width_cases_are_named_and_counted_once )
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

SYMSALA_TEST( framework_statistics_count_respects_the_build_configuration )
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

SYMSALA_TEST( framework_type_checks_preserve_decltype_and_do_not_evaluate )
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

SYMSALA_TEST( framework_throws_checks_evaluate_the_expression_once )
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

SYMSALA_TEST( framework_throws_checks_reject_missing_or_wrong_exceptions )
{
    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        SYMSALA_CHECK_THROWS_AS( std::logic_error,
            (void) 0 ) );
    SYMSALA_CHECK_THROWS_AS( std::logic_error,
        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            throw std::logic_error( "wrong type" ) ) );
}

} // namespace sala::sym::test
