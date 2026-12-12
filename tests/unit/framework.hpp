#pragma once

#include "smt/context.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace sala::sym::test
{

struct TestCase
{
    const char *name;
    void ( *run )();
};

inline auto &registry()
{
    static std::vector< TestCase > tests;
    return tests;
}

struct Registration
{
    Registration( const char *name, void ( *run )() )
    {
        registry().push_back( { name, run } );
    }
};

inline unsigned passed = 0;
inline unsigned failed = 0;
inline std::string active_test;

template< typename Callback >
void subtest( const std::string &name, Callback &&callback )
{
    struct Scope
    {
        std::string previous;
        ~Scope() { active_test = std::move( previous ); }
    };
    Scope scope{ std::exchange( active_test,
        active_test.empty()
            ? name
            : active_test + " / " + name ) };

    const auto completed = passed + failed;
    try
    {
        callback();
        if ( passed + failed == completed )
            ++passed;
    }
    catch ( const std::exception &error )
    {
        ++failed;
        std::cerr << "FAIL " << active_test << ": " << error.what() << '\n';
    }
}

inline void check( bool condition, const char *expression, const char *file, int line )
{
    if ( !condition )
    {
        throw std::runtime_error( std::string( file ) + ':' + std::to_string( line )
            + ": check failed: " + expression );
    }
}

template< typename Actual, typename Expected = Actual >
struct Comparison
{
    const Actual &actual;
    const Expected &expected;
};

using ExprComparison = Comparison< Expr >;

template< typename L, typename R >
void check_equal( Comparison< L, R > comparison,
    const char *expression, const char *file, int line )
{
    check( comparison.actual == comparison.expected, expression, file, line );
}

template< typename T, typename Variant >
bool result_is( const Variant &result )
{
    return std::holds_alternative< T >( result );
}

inline void check_expr( smt::SolverFactory &solvers, ExprComparison comparison,
    const char *file, int line )
{
    const auto &[ actual, expected ] = comparison;
    auto &ctx = solvers.terms();
    check( &actual.ctx() == &ctx && &expected.ctx() == &ctx,
        "expressions belong to the same context", file, line );

    const auto different = actual != expected;
    if ( different.simplify().is_false() )
        return;

    auto solver = solvers.create();
    solver.add( different );

    check( solver.check() == smt::SolverStatus::UNSAT,
        "expressions are equivalent", file, line );
}

template< typename Exception, typename Callback >
void check_throws( Callback &&callback, const char *expression, const char *file, int line )
{
    try
    {
        callback();
    }
    catch ( const Exception & )
    {
        return;
    }

    check( false, expression, file, line );
}

#define SYMSALA_TEST( NAME ) \
    void NAME(); \
    inline ::sala::sym::test::Registration registration_##NAME( #NAME, &NAME ); \
    void NAME()

#define SYMSALA_CHECK( CONDITION ) \
    ::sala::sym::test::check( bool( CONDITION ), #CONDITION, __FILE__, __LINE__ )

#define SYMSALA_CHECK_VARIANT( TYPE, ... ) \
    ::sala::sym::test::check( ::sala::sym::test::result_is< TYPE >( __VA_ARGS__ ), \
        #__VA_ARGS__ " holds " #TYPE, __FILE__, __LINE__ )

#define SYMSALA_CHECK_EQUAL( ... ) \
    ::sala::sym::test::check_equal( ::sala::sym::test::Comparison __VA_ARGS__, \
        #__VA_ARGS__, __FILE__, __LINE__ )

#define SYMSALA_CHECK_EXPR( SOLVERS, ... ) \
    ::sala::sym::test::check_expr( ( SOLVERS ), __VA_ARGS__, __FILE__, __LINE__ )

#define SYMSALA_CHECK_TYPE( EXPECTED, ... ) \
    static_assert( std::is_same_v< decltype( __VA_ARGS__ ), EXPECTED > )

#define SYMSALA_CHECK_THROWS_AS( EXCEPTION, ... ) \
    ::sala::sym::test::check_throws< EXCEPTION >( \
        [ & ] { (void) ( __VA_ARGS__ ); }, #__VA_ARGS__, __FILE__, __LINE__ )

template< typename T, typename Variant >
const T &result_as( const Variant &result )
{
    SYMSALA_CHECK_VARIANT( T, result );
    return std::get< T >( result );
}

template< typename T, typename Variant >
const T &result_as( const Variant && ) = delete;

} // namespace sala::sym::test
