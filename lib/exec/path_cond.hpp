#pragma once

#include "core/error.hpp"
#include "core/types.hpp"
#include "expr/expr.hpp"

#include <vector>


namespace sala::sym::exec
{

struct PathCond
{
    void add( const Expr &constraint )
    {
        ASSERT( constraint.valid(), "invalid path constraint" );
        ASSERT( constraint.is_bool(), "path constraint must be boolean" );
        ASSERT( !_context || _context == &constraint.ctx(),
            "path constraint belongs to a different context" );

        if ( !constraint.is_true() )
            _constraints.push_back( constraint );

        _context = &constraint.ctx();
    }

    auto begin() const { return _constraints.begin(); }
    auto end() const { return _constraints.end(); }

    view< Expr > constraints() const { return _constraints; }

private:

    Expr::Context *_context = nullptr;
    std::vector< Expr > _constraints;
};

} // namespace sala::sym::exec
