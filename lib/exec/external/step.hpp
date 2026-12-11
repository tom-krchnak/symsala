#pragma once

#include "exec/eval/outcome.hpp"


namespace sala::sym::exec
{

struct MemoryAccess;
struct Queries;

namespace external
{

    eval::Outcomes step( State &, MemoryAccess &, StateManager &, Queries & );

} // namespace external

} // namespace sala::sym::exec
