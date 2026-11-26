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

        auto &[ child, result ] = outcomes.front();
        SYMSALA_CHECK( child == &state );

        if ( auto *error = std::get_if< exec::eval::GuardedError >( &result ) )
        {
            auto visitor = []( const auto &failure ) { return failure.reason; };
            throw ERROR( std::visit( visitor, error->error ) );
        }

        return std::move( result );
    }

    void check_unsupported( exec::State &state )
    {
        program = Program( source );
        auto outcomes = evaluator.step( state );
        SYMSALA_CHECK_EQUAL( outcomes.size(), 1u );
        SYMSALA_CHECK( outcomes.front().state == &state );

        const auto &failure = std::get< exec::eval::GuardedError >(
            outcomes.front().result );

        SYMSALA_CHECK_EQUAL( std::get< mem::Incomplete >( failure.error ).kind,
            mem::IncompleteKind::Unsupported );
    }

    const sala::Program &source;
    Program program;
    exec::eval::Evaluator evaluator;
};

} // namespace sala::sym::test
