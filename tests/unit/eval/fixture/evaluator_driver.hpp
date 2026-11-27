#pragma once

#include "framework.hpp"
#include "exec/eval/eval.hpp"


namespace sala::sym::test
{

struct EvaluatorDriver
{
    EvaluatorDriver( const sala::Program &program, exec::MemoryAccess &memory,
            EvalStatistics &stats )
        : source( program )
        , program( source )
        , evaluator( this->program, memory, stats )
    {}

    exec::eval::Result step( exec::State &state )
    {
        program = Program( source );
        auto outcomes = evaluator.step( state );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );

        auto &outcome = outcomes.front();
        SYMSALA_CHECK_EQUAL( {
            .actual = outcome.state,
            .expected = &state,
        } );

        if ( outcome.is_error() )
            throw ERROR( outcome.error().error.reason() );

        return std::move( outcome.result );
    }

    void check_unsupported( exec::State &state )
    {
        program = Program( source );
        auto outcomes = evaluator.step( state );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.front().state,
            .expected = &state,
        } );

        SYMSALA_CHECK( outcomes.front().is_error() );
        const auto &failure = outcomes.front().error();

        SYMSALA_CHECK_EQUAL( {
            .actual = failure.error.incomplete().kind,
            .expected = mem::IncompleteKind::Unsupported,
        } );
    }

    const sala::Program &source;
    Program program;
    exec::eval::Evaluator evaluator;
};

} // namespace sala::sym::test
