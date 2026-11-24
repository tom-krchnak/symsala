#pragma once

#include "expr/expr.hpp"
#include "mem/error.hpp"

#include <variant>


namespace sala::sym::mem
{

template< typename State, typename T >
struct Success
{
    State state;
    T value;
};

template< typename State, typename T >
struct Outcome
{
    using Result = std::variant< Success< State, T >, Fault, Incomplete >;

    Expr guard;
    Result result;
};

} // namespace sala::sym::mem
