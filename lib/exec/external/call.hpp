#pragma once

#include "exec/eval/outcome.hpp"


namespace sala::sym::exec
{

struct MemoryAccess;

namespace external
{

struct InputPolicy
{
    const ConcreteTestCase *forced = nullptr;
    bool retain_memory = false;
};

struct Complete {};
struct Abort {};

struct StartOperation
{
    ExternalOperation operation;
};

using CallResult = std::variant< eval::Advance, eval::GuardedError,
    Complete, Abort, StartOperation >;

struct CallOutcome
{
    State *state;
    CallResult result;
};

using CallOutcomes = std::vector< CallOutcome >;

CallOutcomes call( State &, const sala::Function &, eval::Call &,
    MemoryAccess &, InputPolicy = {} );

} // namespace external
} // namespace sala::sym::exec
