#pragma once

#include "analysis/test_case.hpp"
#include "core/program.hpp"

namespace sala::sym::finite
{

inline constexpr u32 max_input_depth = 32;
inline constexpr u32 max_constant_entries = 4'096;

struct ProbeResult
{
    opt< ConcreteTestCase > candidate;
    bool recognized = false;
    u32 states = 0;
    u32 transitions = 0;
    u64 instructions = 0;
};

ProbeResult probe( const Program &, const std::string &target );

} // namespace sala::sym::finite
