#pragma once

#include "smt_be/types.hpp"

#include <z3++.h>


namespace sala::sym::smt
{

inline Z3_ast ast( ExprHandle h )
{
    return reinterpret_cast< Z3_ast >( h );
}

inline ExprHandle handle( Z3_ast a )
{
    return reinterpret_cast< ExprHandle >( a );
}

} // namespace sala::sym::smt
