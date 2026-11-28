#pragma once

#include "core/types.hpp"


namespace sala::sym
{

struct ExecStatistics
{
    u64 states = 0;
    u64 running = 0;
    u64 completed = 0;
    u64 aborted = 0;
    u64 covered = 0;
    u64 infeasible = 0;
    u64 errors = 0;
    u64 incomplete = 0;

    u64 forks = 0;
    u64 max_pending_states = 0;
};

struct EvalStatistics
{
    u64 instructions = 0;
};

struct SolverStatistics
{
    u64 queries = 0;
    u64 sat = 0;
    u64 unsat = 0;
    u64 unknown = 0;

    u64 timeouts = 0;
    u64 unsupported = 0;
    u64 failures = 0;
    u64 time_ns = 0;
};

struct Statistics
{
    static constexpr bool enabled = SYMSALA_ENABLE_STATISTICS;

    ExecStatistics exec;
    EvalStatistics eval;
    SolverStatistics solver;
};

} // namespace sala::sym
