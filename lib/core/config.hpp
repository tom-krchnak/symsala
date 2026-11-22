#pragma once

#include "search/types.hpp"
#include "smt_be/types.hpp"


namespace sala::sym
{

struct SearchConfig
{
    search::Strategy strategy = search::Strategy::DFS;
};

struct SolverConfig
{
    smt::ProviderKind provider = smt::ProviderKind::Z3;
};

struct ExecConfig
{
    SearchConfig search;
    SolverConfig solver;
};

} // namespace sala::sym
