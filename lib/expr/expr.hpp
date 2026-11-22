#pragma once

#include "core/types.hpp"
#include "expr/op.hpp"
#include "expr/sort.hpp"
#include "smt_be/types.hpp"

#include <cstddef>
#include <string>


namespace sala::sym
{

namespace expr
{
    struct Context;
} // namespace expr

namespace smt
{
    struct Model;
    struct Solver;
} // namespace smt


struct Expr
{
    using Op      = expr::Op;
    using Sort    = expr::Sort;
    using Kind    = expr::Kind;
    using Context = expr::Context;

    Expr() noexcept = default;
    ~Expr();

    Expr( const Expr & );
    Expr( Expr && ) noexcept;
    Expr &operator=( const Expr & );
    Expr &operator=( Expr && ) noexcept;

    [[nodiscard]] Context &ctx() const;

    [[nodiscard]] Sort sort() const;
    [[nodiscard]] Op op() const;

    [[nodiscard]] bool valid() const noexcept { return _owner != nullptr; }

    [[nodiscard]] bool is_bool() const  { return sort().kind() == Kind::Bool;  }
    [[nodiscard]] bool is_bv() const    { return sort().kind() == Kind::BV;    }
    [[nodiscard]] bool is_fp() const    { return sort().kind() == Kind::Float; }
    [[nodiscard]] bool is_array() const { return sort().kind() == Kind::Array; }

    [[nodiscard]] bool is_true() const    { return op() == Op::True;    }
    [[nodiscard]] bool is_false() const   { return op() == Op::False;   }
    [[nodiscard]] bool is_numeral() const { return op() == Op::Numeral; }

    [[nodiscard]] u32 width() const { return sort().width(); }

    [[nodiscard]] u32 child_count() const;
    [[nodiscard]] Expr child( u32 index ) const;

    [[nodiscard]] Expr extract( u32 high, u32 low ) const;
    [[nodiscard]] u32 parameter( u32 index ) const;
    [[nodiscard]] opt< u64 > numeral_u64() const;
    [[nodiscard]] std::string numeral_string() const;

    [[nodiscard]] bool identical( const Expr &other ) const;
    [[nodiscard]] std::size_t identity_hash() const;
    [[nodiscard]] std::string str() const;

    [[nodiscard]] Expr simplify( u32 max_steps = 0 ) const;

private:

    Context *_owner = nullptr;
    smt::ExprHandle _handle = 0;

    Expr( Context *owner, smt::ExprHandle handle );
    //
    // friend class ExprContext;
    // friend class Backend;
    friend class smt::Solver;
    friend class smt::Model;
    // friend class MemoryReader;
};

} // namespace sala::sym::expr
