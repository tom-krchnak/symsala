#pragma once

#include "expr/expr.hpp"

namespace sala::sym::mem::ops
{

struct AddressBounds
{
    u64 low, high;
};

AddressBounds address_bounds( const Expr &start );

} // namespace sala::sym::mem::ops
