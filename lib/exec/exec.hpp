#pragma once

#include "core/config.hpp"
#include "core/types.hpp"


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
};

} // namespace sala::sym
