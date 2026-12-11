#pragma once

#include "core/types.hpp"
#include "expr/context.hpp"
#include "expr/sort.hpp"
#include "smt_be/solver.hpp"

#include <string>
#include <string_view>


namespace sala::sym::smt::backend
{

struct Provider
{
    virtual ~Provider() = default;

    [[nodiscard]] virtual ProviderKind kind() const noexcept = 0;
    [[nodiscard]] virtual const char *version() const = 0;

    virtual void retain( ExprHandle ) noexcept = 0;
    virtual void release( ExprHandle ) noexcept = 0;

    [[nodiscard]] virtual Expr::Sort sort( Expr::Context &, ExprHandle ) const = 0;
    [[nodiscard]] virtual Expr::Op op( ExprHandle ) const = 0;

    [[nodiscard]] virtual ExprHandle boolean( bool ) = 0;
    [[nodiscard]] virtual ExprHandle numeral( std::string_view decimal, u32 width ) = 0;
    [[nodiscard]] virtual ExprHandle numeral_u64( u64 value, u32 width ) = 0;
    [[nodiscard]] virtual ExprHandle symbol( std::string_view name, expr::Sort, bool fresh ) = 0;
    [[nodiscard]] virtual ExprHandle rounding( bool nearest ) = 0;

    // Operand spans are borrowed for this call only and must not be retained.
    [[nodiscard]] virtual ExprHandle make( expr::Op, view< ExprHandle >, u64, u64 ) = 0;
    [[nodiscard]] virtual ExprHandle const_array( expr::Sort index, ExprHandle value ) = 0;

    [[nodiscard]] virtual ExprHandle simplify_select(
        ExprHandle array, ExprHandle index ) = 0;
    [[nodiscard]] virtual ExprHandle substitute( ExprHandle term,
        view< ExprHandle > from, view< ExprHandle > to ) = 0;

    [[nodiscard]] virtual ExprHandle range_fill( ExprHandle array, ExprHandle start,
        ExprHandle length, ExprHandle value, opt< u64 > finite_bound ) = 0;
    [[nodiscard]] virtual ExprHandle range_copy( ExprHandle dest, ExprHandle source,
        ExprHandle length, ExprHandle dst_start, ExprHandle src_start,
        opt< u64 > finite_bound ) = 0;

    [[nodiscard]] virtual u32 child_count( ExprHandle ) const = 0;
    [[nodiscard]] virtual ExprHandle child( ExprHandle, u32 ) const = 0;

    [[nodiscard]] virtual u32 param( ExprHandle, u32 ) const = 0;
    [[nodiscard]] virtual opt< u64 > numeral_u64( ExprHandle ) const = 0;
    [[nodiscard]] virtual std::string numeral_string( ExprHandle ) const = 0;

    [[nodiscard]] virtual bool identical( ExprHandle, ExprHandle ) const = 0;
    [[nodiscard]] virtual u64 hash( ExprHandle ) const = 0;

    [[nodiscard]] virtual std::string display( ExprHandle ) const = 0;

    [[nodiscard]] virtual ExprHandle simplify( ExprHandle, u32 max_steps ) = 0;

    [[nodiscard]] virtual ptr< Solver > solver() = 0;
};

} // namespace sala::sym::smt::backend
