#pragma once

#include "exec/state.hpp"

#include <variant>


namespace sala::sym::exec::eval
{

    struct GuardedError
    {
        Terminal::Error error;
        Expr guard;
    };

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

    using Result = std::variant<
        Advance, Return, Halt, Jump, Branch, Call,
        GuardedError
    >;

    struct Outcome
    {
        State *state;
        Result result;
    };

    using Outcomes = std::vector< Outcome >;

} // namespace sala::sym::exec::eval
