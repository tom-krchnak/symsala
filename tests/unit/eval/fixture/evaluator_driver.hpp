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
        SYMSALA_CHECK_EQUAL( outcomes.size(), 1u );

        auto &outcome = outcomes.front();
        SYMSALA_CHECK( outcome.state == &state );

        if ( outcome.is_error() )
            throw ERROR( outcome.error().error.reason() );

        return std::move( outcome.result );
    }

    void check_unsupported( exec::State &state )
    {
        program = Program( source );
        auto outcomes = evaluator.step( state );
        SYMSALA_CHECK_EQUAL( outcomes.size(), 1u );
        SYMSALA_CHECK( outcomes.front().state == &state );

        SYMSALA_CHECK( outcomes.front().is_error() );
        const auto &failure = outcomes.front().error();

        SYMSALA_CHECK_EQUAL( failure.error.incomplete().kind,
            mem::IncompleteKind::Unsupported );
    }

    const sala::Program &source;
    Program program;
    exec::eval::Evaluator evaluator;
};

} // namespace sala::sym::test
