#pragma once

#include "eval/fixture/evaluator.hpp"


namespace sala::sym::test
{

struct StackEvaluatorFixture : EvaluatorFixture
{
    explicit StackEvaluatorFixture( unsigned bits )
        : EvaluatorFixture( { bits / 8 }, {}, bits )
    {}

    exec::eval::Outcomes step()
    {
        evaluator->program = Program( program );
        return evaluator->evaluator.step( *state );
    }
};

} // namespace sala::sym::test
