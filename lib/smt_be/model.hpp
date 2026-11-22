#pragma once

#include "smt_be/types.hpp"


namespace sala::sym::smt::backend
{

struct Model
{
    virtual ~Model() = default;
    [[nodiscard]] virtual ExprHandle eval( ExprHandle expr, bool completion ) const = 0;
};

} // namespace sala::sym::smt::backend
