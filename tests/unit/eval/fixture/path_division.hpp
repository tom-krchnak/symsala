#pragma once

#include "eval/fixture/evaluator.hpp"
#include "exec/fixture/query_failure.hpp"


namespace sala::sym::test
{

struct PathDivisionFixture : EvaluatorFixture
{
    PathDivisionFixture( u32 bits, QueryFaults &faults )
        : EvaluatorFixture( { bits / 8, bits / 8, bits / 8 }, {}, bits,
            make_ptr< FaultProvider >( faults ) ), bits( bits )
    {}

    void certify( const Expr &guard )
    {
        state->path_cond.add( guard );
        const auto result = queries.may_be_true_on_path( ctx.TRUE, state->path_cond );
        SYMSALA_CHECK( result.has_value() && result.value() );
        SYMSALA_CHECK( state->path_cond.known_feasible() );
    }

    exec::eval::Outcomes run( Opcode opcode, Modifier modifier )
    {
        add_binary( opcode, 0, 1, 2, modifier );
        evaluator->program = Program( program );
        return evaluator->evaluator.step( *state );
    }

    void check_error( const exec::eval::Outcomes &outcomes, mem::IncompleteKind kind )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( outcomes[ 0 ].is_error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes[ 0 ].error().error.incomplete().kind,
            .expected = kind
        } );
    }

    u32 bits;
};

} // namespace sala::sym::test
