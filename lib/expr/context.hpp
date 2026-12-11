#pragma once

#include "core/types.hpp"
#include "expr/expr.hpp"
#include "expr/op.hpp"
#include "expr/sort.hpp"

#include <string_view>




namespace sala::sym
{

namespace smt
{
struct Context;

namespace backend
{
struct Provider;

} // namespace backend
} // namespace smt

namespace expr
{

struct Context
{
private:

    smt::backend::Provider *_backend;

public:

    const Expr TRUE;
    const Expr FALSE;

    Context( const Context & ) = delete;
    Context &operator=( const Context & ) = delete;

    Sort bool_sort() noexcept;
    Sort bv_sort( u32 width );
    Sort fp_sort( u32 exponent, u32 significand );
    Sort rounding_sort() noexcept;
    Sort array_sort( Sort index, Sort element );

    Expr bool_val( bool value );
    Expr bv_val( u64 value, u32 width );

    Expr bv_zero( u32 width );
    Expr bv_one( u32 width );
    Expr bv_ones( u32 width );
    Expr bv_val( std::string_view decimal, unsigned width );

    Expr named( std::string_view name, Sort sort );
    Expr fresh( std::string_view prefix, Sort sort );

    Expr rne();
    Expr rtz();

    Expr make( Op op, view< Expr > args, u64 param0 = 0, u64 param1 = 0 );
    Expr make( Op op, const Expr &arg, u64 p0 = 0, u64 p1 = 0 );
    Expr make( Op op, const Expr &a, const Expr &b, u64 p0 = 0, u64 p1 = 0 );
    Expr make( Op op, const Expr &a, const Expr &b, const Expr &c );

    Expr const_array( Sort index, const Expr &value );

    Expr array_select( const Expr &array, const Expr &index );
    Expr simplify_select( const Expr &array, const Expr &index );

    Expr array_store( const Expr &array, const Expr &index, const Expr &value );

    Expr range_fill( const Expr &array, const Expr &start, const Expr &length,
        const Expr &value, opt< u64 > finite_bound = {} );
    Expr range_copy( const Expr &dest, const Expr &source, const Expr &length,
        const Expr &dst_start, const Expr &src_start, opt< u64 > finite_bound = {} );

    Expr fp_canonical_bits( const Expr &floating );
    Expr substitute( const Expr &term, view< Expr > from, view< Expr > to );

private:

    explicit Context( smt::backend::Provider &backend );

    smt::ExprHandle operand( const Expr & ) const;

    [[nodiscard]] smt::backend::Provider &backend() const noexcept
    {
        return *_backend;
    }

    friend struct sala::sym::Expr;
    friend struct smt::Context;
};

} // namespace expr
} // namespace sala::sym
