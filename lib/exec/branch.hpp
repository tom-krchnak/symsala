#pragma once

#include "exec/eval/outcome.hpp"
#include "exec/queries.hpp"
#include "exec/state.hpp"

#include <vector>


namespace sala::sym::exec
{

struct BranchArm
{
    State *state;
    u32 block;
    Expr guard;
    opt< mem::Incomplete > failure;
};

std::vector< BranchArm > fork_branch( State &,
    const eval::Branch &, StateManager &, Queries & );

} // namespace sala::sym::exec
