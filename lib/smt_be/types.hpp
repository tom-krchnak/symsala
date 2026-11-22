#pragma once

#include "core/types.hpp"


namespace sala::sym::smt
{

using ExprHandle = std::uintptr_t;

enum class ProviderKind : u8
{
    Z3,
};

enum class SolverStatus
{
    SAT,
    UNSAT,
    UNKNOWN,
};


} // namespace sala::sym::smt
