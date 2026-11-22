#pragma once

#include "smt/context.hpp"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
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

template< typename Callback >
void subtest( const std::string &name, Callback &&callback )
{
    try
    {
        callback();
        ++passed;
    }
    catch ( const std::exception &error )
    {
        ++failed;
        std::cerr << "FAIL " << name << ": " << error.what() << '\n';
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

template< typename L, typename R >
void check_equal( const L &actual, const R &expected,
    const char *lhs, const char *rhs, const char *file, int line )
{
    check( actual == expected, ( std::string( lhs ) + " == " + rhs ).c_str(), file, line );
}

inline void check_expr( smt::SolverFactory &solvers, const Expr &actual,
    const Expr &expected, const char *file, int line )
{
    auto &ctx = solvers.terms();
    check( &actual.ctx() == &ctx && &expected.ctx() == &ctx,
        "expressions belong to the same context", file, line );

    const auto different = ctx.make( Expr::Op::Distinct, actual, expected );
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

#define SYMSALA_CHECK_EQUAL( LHS, RHS ) \
    ::sala::sym::test::check_equal( ( LHS ), ( RHS ), #LHS, #RHS, __FILE__, __LINE__ )

#define SYMSALA_CHECK_EXPR( SOLVERS, ACTUAL, EXPECTED ) \
    ::sala::sym::test::check_expr( ( SOLVERS ), ( ACTUAL ), ( EXPECTED ), __FILE__, __LINE__ )

#define SYMSALA_CHECK_THROWS_AS( EXPRESSION, EXCEPTION ) \
    ::sala::sym::test::check_throws< EXCEPTION >( \
        [ & ] { (void) ( EXPRESSION ); }, #EXPRESSION, __FILE__, __LINE__ )

} // namespace sala::sym::test
