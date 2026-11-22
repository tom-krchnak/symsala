#pragma once

#include "core/config.hpp"
#include "core/types.hpp"
#include "expr/context.hpp"
#include "mem/memory.hpp"
#include "smt/context.hpp"


namespace sala::sym
{

enum class RunResult
{
    Exhausted,
    Covered,
    Incomplete
};


struct Executor
{
    Executor( const Program &program, const ExecConfig &config );

    RunResult run();

private:

    const Program &_program;
    const ExecConfig &_config;

    smt::Context _smt;
    Expr::Context &_ctx;

    ptr< Memory > _mem;
};

} // namespace sala::sym
