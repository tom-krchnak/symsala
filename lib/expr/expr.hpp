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
    [[nodiscard]] u64 identity_hash() const;
    [[nodiscard]] std::string str() const;

    [[nodiscard]] Expr simplify( u32 max_steps = 0 ) const;

private:

    Context *_owner = nullptr;
    smt::ExprHandle _handle = 0;

    Expr( Context *owner, smt::ExprHandle handle );
    //
    friend struct expr::Context;
    // friend class Backend;
    friend class smt::Solver;
    friend class smt::Model;
    // friend class MemoryReader;
};

Expr ite( const Expr &guard, const Expr &yes, const Expr &no );
Expr select( const Expr &array, const Expr &index );
Expr store( const Expr &array, const Expr &index, const Expr &value );
Expr zext( const Expr &value, u32 extra );
Expr sext( const Expr &value, u32 extra );
Expr concat( const Expr &a, const Expr &b );
Expr extract( const Expr &value, u32 high, u32 low );

Expr eq( const Expr &a, const Expr &b );
Expr distinct( const Expr &a, const Expr &b );
Expr implies( const Expr &a, const Expr &b );
Expr udiv( const Expr &a, const Expr &b );
Expr sdiv( const Expr &a, const Expr &b );
Expr urem( const Expr &a, const Expr &b );
Expr srem( const Expr &a, const Expr &b );
Expr ult( const Expr &a, const Expr &b );
Expr ule( const Expr &a, const Expr &b );
Expr ugt( const Expr &a, const Expr &b );
Expr uge( const Expr &a, const Expr &b );
Expr slt( const Expr &a, const Expr &b );
Expr sle( const Expr &a, const Expr &b );
Expr sgt( const Expr &a, const Expr &b );
Expr sge( const Expr &a, const Expr &b );
Expr shl( const Expr &a, const Expr &b );
Expr lshr( const Expr &a, const Expr &b );
Expr ashr( const Expr &a, const Expr &b );

Expr fp_eq( const Expr &a, const Expr &b );
Expr fp_lt( const Expr &a, const Expr &b );
Expr fp_le( const Expr &a, const Expr &b );
Expr fp_gt( const Expr &a, const Expr &b );
Expr fp_ge( const Expr &a, const Expr &b );
Expr fp_is_nan( const Expr &value );
Expr fp_from_bits( const Expr &bits, Expr::Sort target );
Expr fp_to_bits( const Expr &value );
Expr fp_convert( const Expr &value, Expr::Sort target );
Expr fp_to_bv( const Expr &value, u32 width, bool signed_result );
Expr bv_to_fp( const Expr &bits, Expr::Sort target, bool signed_input );

Expr operator==( const Expr &a, const Expr &b );
Expr operator!=( const Expr &a, const Expr &b );
Expr operator+( const Expr &a, const Expr &b );
Expr operator-( const Expr &a, const Expr &b );
Expr operator*( const Expr &a, const Expr &b );
Expr operator/( const Expr &a, const Expr &b );
Expr operator%( const Expr &a, const Expr &b );
Expr operator<( const Expr &a, const Expr &b );
Expr operator<=( const Expr &a, const Expr &b );
Expr operator>( const Expr &a, const Expr &b );
Expr operator>=( const Expr &a, const Expr &b );
Expr operator&( const Expr &a, const Expr &b );
Expr operator|( const Expr &a, const Expr &b );
Expr operator^( const Expr &a, const Expr &b );
Expr operator~( const Expr &value );
Expr operator!( const Expr &value );

// these operators do not short-circuit
Expr operator&&( const Expr &a, const Expr &b );
Expr operator||( const Expr &a, const Expr &b );
Expr operator-( const Expr &value );

} // namespace sala::sym
