#pragma once

#include "framework.hpp"
#include "exec/fixture/path_allocations.hpp"
#include "fixture/backend_faults.hpp"

#include <array>
#include <vector>


namespace sala::sym::test
{

struct ConstructionCase
{
    const char *name;
    Expr::Op op;
    u32 arity;
    u64 p0 = 0;
    u64 p1 = 0;
};

inline constexpr ConstructionCase small_constructions[] =
{
    { "negation", Expr::Op::Neg, 1 },
    { "addition", Expr::Op::Add, 2 },
    { "conditional", Expr::Op::Ite, 3 },
    { "conjunction", Expr::Op::And, 2 },
    { "disjunction", Expr::Op::Or, 2 },
    { "distinct", Expr::Op::Distinct, 2 },
    { "extract", Expr::Op::Extract, 1, 6, 2 },
};

struct InvalidConstruction
{
    const char *name;
    u32 arity;
    u32 position;
    bool span;
};

inline constexpr InvalidConstruction invalid_constructions[] =
{
    { "unary direct", 1, 0, false },
    { "binary direct first", 2, 0, false },
    { "binary direct last", 2, 1, false },
    { "ternary direct first", 3, 0, false },
    { "ternary direct middle", 3, 1, false },
    { "ternary direct last", 3, 2, false },
    { "unary span", 1, 0, true },
    { "binary span first", 2, 0, true },
    { "binary span last", 2, 1, true },
    { "ternary span first", 3, 0, true },
    { "ternary span middle", 3, 1, true },
    { "ternary span last", 3, 2, true },
    { "variadic span first", 4, 0, true },
    { "variadic span second", 4, 1, true },
    { "variadic span third", 4, 2, true },
    { "variadic span last", 4, 3, true },
};

struct ConstructionFixture : BackendFaultFixture
{
    std::vector< Expr > arguments( const ConstructionCase &test, u32 width = 32 )
    {
        std::vector< Expr > args;
        args.reserve( test.arity );
        for ( u32 i = 0; i < test.arity; ++i )
        {
            const bool boolean = test.op == Expr::Op::And
                || test.op == Expr::Op::Or
                || ( test.op == Expr::Op::Ite && i == 0 );
            args.push_back( ctx.fresh( "operand",
                boolean ? ctx.bool_sort() : ctx.bv_sort( width ) ) );
        }

        return args;
    }

    Expr construct( const ConstructionCase &test, view< Expr > args, bool span )
    {
        if ( span )
            return ctx.make( test.op, args, test.p0, test.p1 );

        switch ( args.size() )
        {
            case 1:
                return ctx.make( test.op, args[ 0 ], test.p0, test.p1 );
            case 2:
                return ctx.make( test.op, args[ 0 ], args[ 1 ], test.p0, test.p1 );
            case 3:
                return ctx.make( test.op, args[ 0 ], args[ 1 ], args[ 2 ] );
        }

        UNREACHABLE();
    }

    void check_shape( const Expr &result, const ConstructionCase &test,
        view< Expr > args, u32 width = 32 )
    {
        SYMSALA_CHECK( result.valid() );
        SYMSALA_CHECK_EQUAL( {
            .actual = &result.ctx(),
            .expected = &ctx
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.op(),
            .expected = test.op
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.child_count(),
            .expected = test.arity
        } );

        for ( u32 i = 0; i < args.size(); ++i )
            SYMSALA_CHECK( result.child( i ).identical( args[ i ] ) );

        if ( test.op == Expr::Op::And || test.op == Expr::Op::Or
            || test.op == Expr::Op::Distinct )
        {
            SYMSALA_CHECK( result.is_bool() );
        }
        else
        {
            SYMSALA_CHECK( result.is_bv() );
            SYMSALA_CHECK_EQUAL( {
                .actual = result.width(),
                .expected = test.op == Expr::Op::Extract ? 5u : width
            } );
        }

        if ( test.op == Expr::Op::Extract )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = result.parameter( 0 ),
                .expected = test.p0
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = result.parameter( 1 ),
                .expected = test.p1
            } );
        }
    }
};

} // namespace sala::sym::test
