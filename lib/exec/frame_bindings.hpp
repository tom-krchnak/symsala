#pragma once

#include "expr/expr.hpp"

#include <vector>


namespace sala::sym::exec
{

class FrameBindings
{
public:

    FrameBindings() = default;
    FrameBindings( const FrameBindings & );
    FrameBindings &operator=( const FrameBindings & );

    void reserve( u64 parameters, u64 locals );
    void add_local( Expr );
    void add_parameter( Expr );
    void set_local( u64 index, Expr );

    void bind_concrete( std::vector< u64 > bases, u64 parameters, Expr anchor );

    u64 local_count() const { return _locals.size(); }
    u64 parameter_count() const { return _params.size(); }

    const Expr &local_address( u64 index ) const;
    const Expr &parameter_address( u64 index ) const;
    const std::vector< Expr > &locals() const;
    const std::vector< Expr > &params() const;

    u64 materialized_count() const;

private:

    const Expr &address( std::vector< Expr > &, u64 index, u64 offset ) const;
    void materialize( std::vector< Expr > &, u64 offset ) const;

    mutable std::vector< Expr > _locals;
    mutable std::vector< Expr > _params;
    std::vector< u64 > _bases;
    u64 _base_params = 0;
    Expr _anchor;
};

} // namespace sala::sym::exec
