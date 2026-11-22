#pragma once

#include "smt_be/types.hpp"


namespace sala::sym
{

struct SolverConfig
{
    smt::ProviderKind provider = smt::ProviderKind::Z3;
};

struct ExecConfig
{
    SolverConfig solver;
};

} // namespace sala::sym
