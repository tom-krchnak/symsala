#pragma once

#include "smt/types.hpp"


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
