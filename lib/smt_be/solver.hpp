#pragma once

#include "smt_be/model.hpp"
#include "smt_be/types.hpp"

#include <string>


namespace sala::sym::smt::backend
{

struct Solver
{
    virtual ~Solver() = default;

    virtual void reset() = 0;
    virtual void add( ExprHandle assertion ) = 0;

    virtual void prepare_model_terms( view< ExprHandle > terms ) = 0;
    virtual void prepare_check() {}
    virtual void finish_check() {}

    [[nodiscard]] virtual SolverStatus check() = 0;
    [[nodiscard]] virtual bool supports_assumptions() const { return false; }
    [[nodiscard]] virtual SolverStatus check_assuming( ExprHandle )
    {
        return SolverStatus::UNKNOWN;
    }

    [[nodiscard]] virtual std::string reason_unknown() const = 0;
    [[nodiscard]] virtual ptr< Model > model() const = 0;
};

} // namespace sala::sym::smt::backend
