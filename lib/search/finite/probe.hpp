#pragma once

#include "analysis/test_case.hpp"
#include "core/program.hpp"

namespace sala::sym::finite
{

struct ProbeResult
{
    opt< ConcreteTestCase > candidate;
    bool recognized = false;
    u32 states = 0;
    u32 transitions = 0;
    u64 instructions = 0;
};

// A candidate, never a coverage result. The ordinary executor must confirm it.
ProbeResult probe( const Program &, const std::string &target );

} // namespace sala::sym::finite
