#pragma once

#include "eval/fixture/evaluator.hpp"
#include "expr/fixture/floating.hpp"


namespace sala::sym::test
{

struct FloatingEvaluatorFixture : EvaluatorFixture
{
    FloatingEvaluatorFixture( FloatFormat format, u32 pointer_bits,
            bool predicate = false )
        : EvaluatorFixture( { format.width / 8, format.width / 8,
              predicate ? 1 : format.width / 8 }, {}, pointer_bits )
        , format( format )
    {}

    FloatFormat format;

    Expr binary( Opcode opcode, Modifier modifier, u64 left, u64 right )
    {
        set_local( 0, left );
        set_local( 1, right );
        add_binary( opcode, 2, 0, 1, modifier );
        return evaluate( 2 );
    }

    void check( ExprComparison comparison )
    {
        SYMSALA_CHECK( comparison.actual.is_bv() );
        SYMSALA_CHECK_EQUAL( {
            .actual = comparison.actual.width(),
            .expected = comparison.expected.width(),
        } );
        SYMSALA_CHECK_EXPR( solvers, comparison );
    }

    Expr bits( u64 raw ) { return value( raw, format.width ); }
};

} // namespace sala::sym::test
