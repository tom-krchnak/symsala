#pragma once

#include "core/types.hpp"
#include "expr/expr.hpp"

#include <variant>


namespace sala::sym::exec::instr
{

    struct Advance {};
    struct Return {};
    struct Halt {};

    struct Jump
    {
        u32 block;
    };

    struct Branch
    {
        Expr condition;
        u32 false_block;
        u32 true_block;
    };

    struct Call
    {
        u32 function;
        std::vector< Expr > args;
    };

    // mem::Memory effects are applied by Evaluator through exec::MemoryAccess.
    using Result = std::variant< Advance, Return, Halt, Jump, Branch, Call >;

} // namespace sala::sym::exec::instr
