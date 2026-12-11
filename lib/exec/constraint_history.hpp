#pragma once

#include "expr/expr.hpp"

#include <array>
#include <cstddef>
#include <vector>


namespace sala::sym::exec
{

struct ConstraintHistory
{
    static constexpr std::size_t recent_limit = 8;

    ConstraintHistory() = default;
    ConstraintHistory( const ConstraintHistory & ) = default;
    ConstraintHistory( ConstraintHistory && ) noexcept;
    ConstraintHistory &operator=( ConstraintHistory ) noexcept;

    void swap( ConstraintHistory & ) noexcept;

    bool insert( const Expr & );
    std::size_t size() const { return _size; }
    view< Expr > recent() const;
    const std::vector< Expr > &values() const;

private:

    struct Node;
    ref< Node > _root;
    std::size_t _size = 0;

    std::array< Expr, recent_limit > _recent;
    mutable ref< const std::vector< Expr > > _materialized;

    static Node &writable_leaf( ref< Node > &, u64 hash );
    static void copy_values( const Node *, std::vector< Expr > & );
};

} // namespace sala::sym::exec
