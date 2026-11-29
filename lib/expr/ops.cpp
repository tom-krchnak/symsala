#include "expr/expr.hpp"
#include "expr/context.hpp"

#include <limits>


namespace sala::sym
{
namespace
{

using Op = Expr::Op;

void check_context( const Expr &a, const Expr &b )
{
    ASSERT( a.valid() && b.valid(), "invalid expression operand" );
    ASSERT( &a.ctx() == &b.ctx(),
        "expression operands belong to different contexts" );
}

void check_sort( const Expr &a, const Expr &b )
{
    check_context( a, b );
    ASSERT( a.sort() == b.sort(), "expression operand sorts differ" );
}

Expr bv_binary( Op op, const Expr &a, const Expr &b )
{
    check_sort( a, b );
    ASSERT( a.is_bv(), "bitvector operands required" );

    return a.ctx().make( op, a, b );
}

Expr bool_binary( Op op, const Expr &a, const Expr &b )
{
    check_sort( a, b );
    ASSERT( a.is_bool(), "Boolean operands required" );

    return a.ctx().make( op, a, b );
}

Expr fp_binary( Op op, const Expr &a, const Expr &b )
{
    check_sort( a, b );
    ASSERT( a.is_fp(), "floating-point operands required" );

    return a.ctx().make( op, a, b );
}

Expr arithmetic( Op bv, Op fp, const Expr &a, const Expr &b )
{
    check_sort( a, b );
    ASSERT( a.is_bv() || a.is_fp(), "numeric operands required" );

    return a.ctx().make( a.is_fp() ? fp : bv, a, b );
}

Expr bitwise( Op bv, Op boolean, const Expr &a, const Expr &b )
{
    check_sort( a, b );
    ASSERT( a.is_bv() || a.is_bool(),
        "bitvector or Boolean operands required" );

    return a.ctx().make( a.is_bool() ? boolean : bv, a, b );
}

void check_fp_target( const Expr &value, Expr::Sort target )
{
    ASSERT( value.valid() && &value.ctx() == &target.ctx() );
    ASSERT( target.kind() == Expr::Kind::Float,
        "floating-point target sort required" );
}

opt< Expr > fp_round_trip( const Expr &bits, Expr::Sort target )
{
    if ( bits.op() != Op::Ite )
        return {};

    const bool binary32 = target.exponent_width() == 8 && target.significand_width() == 24;
    const bool binary64 = target.exponent_width() == 11 && target.significand_width() == 53;
    if ( !binary32 && !binary64 )
        return {};

    const auto nan = bits.child( 1 ).numeral_u64();
    const u64 exponent = binary32 ? 0x7f800000ULL : 0x7ff0000000000000ULL;
    const u64 fraction = binary32 ? 0x007fffffULL : 0x000fffffffffffffULL;
    if ( !nan || ( *nan & exponent ) != exponent || ( *nan & fraction ) == 0 )
        return {};

    const auto guard = bits.child( 0 );
    const auto encoded = bits.child( 2 );
    if ( guard.op() != Op::FpIsNaN || encoded.op() != Op::FpToBits )
        return {};

    const auto value = guard.child( 0 );
    if ( value.sort() != target || !value.identical( encoded.child( 0 ) ) )
        return {};

    return value;
}

} // namespace

Expr ite( const Expr &guard, const Expr &yes, const Expr &no )
{
    check_context( guard, yes );
    check_sort( yes, no );
    ASSERT( guard.is_bool(), "ite guard must be Boolean" );

    return guard.ctx().make( Op::Ite, guard, yes, no );
}

Expr select( const Expr &array, const Expr &index )
{
    return array.ctx().array_select( array, index );
}

Expr store( const Expr &array, const Expr &index, const Expr &value )
{
    return array.ctx().array_store( array, index, value );
}

Expr zext( const Expr &value, u32 extra )
{
    ASSERT( value.is_bv(), "zero extension requires a bitvector" );
    ASSERT( extra <= std::numeric_limits< u32 >::max() - value.width() );

    return value.ctx().make( Op::ZExt, value, extra );
}

Expr sext( const Expr &value, u32 extra )
{
    ASSERT( value.is_bv(), "sign extension requires a bitvector" );
    ASSERT( extra <= std::numeric_limits< u32 >::max() - value.width() );

    return value.ctx().make( Op::SExt, value, extra );
}

Expr concat( const Expr &a, const Expr &b )
{
    check_context( a, b );
    ASSERT( a.is_bv() && b.is_bv(), "concatenation requires bitvectors" );
    ASSERT( b.width() <= std::numeric_limits< u32 >::max() - a.width() );

    if ( a.op() == Op::Extract && b.op() == Op::Extract )
    {
        const auto middle = a.parameter( 1 );
        if ( middle && middle - 1 == b.parameter( 0 ) )
        {
            const auto source = a.child( 0 );
            if ( source.identical( b.child( 0 ) ) )
                return source.extract( a.parameter( 0 ), b.parameter( 1 ) );
        }
    }

    return a.ctx().make( Op::Concat, a, b );
}

Expr extract( const Expr &value, u32 high, u32 low )
{
    return value.extract( high, low );
}

Expr eq( const Expr &a, const Expr &b )
{
    check_sort( a, b );

    return a.ctx().make( Op::Eq, a, b );
}

Expr distinct( const Expr &a, const Expr &b )
{
    check_sort( a, b );

    return a.ctx().make( Op::Distinct, a, b );
}

Expr implies( const Expr &a, const Expr &b )
{
    return bool_binary( Op::Implies, a, b );
}

#define EXPR_BV_BINARY( NAME, OP )              \
    Expr NAME( const Expr &a, const Expr &b )   \
    {                                           \
        return bv_binary( Op::OP, a, b );       \
    }

EXPR_BV_BINARY( udiv, UDiv )
EXPR_BV_BINARY( sdiv, SDiv )
EXPR_BV_BINARY( urem, URem )
EXPR_BV_BINARY( srem, SRem )
EXPR_BV_BINARY( ult,  Ult  )
EXPR_BV_BINARY( ule,  Ule  )
EXPR_BV_BINARY( ugt,  Ugt  )
EXPR_BV_BINARY( uge,  Uge  )
EXPR_BV_BINARY( slt,  Slt  )
EXPR_BV_BINARY( sle,  Sle  )
EXPR_BV_BINARY( sgt,  Sgt  )
EXPR_BV_BINARY( sge,  Sge  )
EXPR_BV_BINARY( shl,  Shl  )
EXPR_BV_BINARY( lshr, LShr )
EXPR_BV_BINARY( ashr, AShr )

#undef EXPR_BV_BINARY

#define EXPR_FP_BINARY( NAME, OP )              \
    Expr NAME( const Expr &a, const Expr &b )   \
    {                                           \
        return fp_binary( Op::OP, a, b );       \
    }

EXPR_FP_BINARY( fp_eq, FpEq )
EXPR_FP_BINARY( fp_lt, FpLt )
EXPR_FP_BINARY( fp_le, FpLe )
EXPR_FP_BINARY( fp_gt, FpGt )
EXPR_FP_BINARY( fp_ge, FpGe )

#undef EXPR_FP_BINARY

Expr fp_is_nan( const Expr &value )
{
    ASSERT( value.is_fp(), "floating-point operand required" );

    return value.ctx().make( Op::FpIsNaN, value );
}

Expr fp_from_bits( const Expr &bits, Expr::Sort target )
{
    check_fp_target( bits, target );
    ASSERT( bits.is_bv() && bits.width() == target.width() );

    if ( const auto value = fp_round_trip( bits, target ) )
        return *value;

    return bits.ctx().make( Op::FpFromBits, bits,
        target.exponent_width(), target.significand_width() );
}

Expr fp_to_bits( const Expr &value )
{
    return value.ctx().fp_canonical_bits( value );
}

Expr fp_convert( const Expr &value, Expr::Sort target )
{
    check_fp_target( value, target );
    ASSERT( value.is_fp(), "floating-point operand required" );

    return value.ctx().make( Op::FpToFp, value,
        target.exponent_width(), target.significand_width() );
}

Expr fp_to_bv( const Expr &value, u32 width, bool signed_result )
{
    ASSERT( value.is_fp() && width != 0 );

    const auto op = signed_result ? Op::FpToSBV : Op::FpToUBV;
    return value.ctx().make( op, value, width );
}

Expr bv_to_fp( const Expr &bits, Expr::Sort target, bool signed_input )
{
    check_fp_target( bits, target );
    ASSERT( bits.is_bv(), "bitvector operand required" );

    return bits.ctx().make( signed_input ? Op::FpFromSBV : Op::FpFromUBV,
        bits, target.exponent_width(), target.significand_width() );
}

Expr operator==( const Expr &a, const Expr &b )
{
    return eq( a, b );
}

Expr operator!=( const Expr &a, const Expr &b )
{
    return distinct( a, b );
}

Expr operator+( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Add, Op::FpAdd, a, b );
}

Expr operator-( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Sub, Op::FpSub, a, b );
}

Expr operator*( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Mul, Op::FpMul, a, b );
}

Expr operator/( const Expr &a, const Expr &b )
{
    return arithmetic( Op::SDiv, Op::FpDiv, a, b );
}

Expr operator%( const Expr &a, const Expr &b )
{
    return srem( a, b );
}

Expr operator<( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Slt, Op::FpLt, a, b );
}

Expr operator<=( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Sle, Op::FpLe, a, b );
}

Expr operator>( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Sgt, Op::FpGt, a, b );
}

Expr operator>=( const Expr &a, const Expr &b )
{
    return arithmetic( Op::Sge, Op::FpGe, a, b );
}

Expr operator&( const Expr &a, const Expr &b )
{
    return bitwise( Op::BVAnd, Op::And, a, b );
}

Expr operator|( const Expr &a, const Expr &b )
{
    return bitwise( Op::BVOr, Op::Or, a, b );
}

Expr operator^( const Expr &a, const Expr &b )
{
    return bitwise( Op::BVXor, Op::Xor, a, b );
}

Expr operator&&( const Expr &a, const Expr &b )
{
    return bool_binary( Op::And, a, b );
}

Expr operator||( const Expr &a, const Expr &b )
{
    return bool_binary( Op::Or, a, b );
}


Expr operator~( const Expr &value )
{
    ASSERT( value.is_bool() || value.is_bv() );

    const auto op = value.is_bool() ? Op::Not : Op::BVNot;
    return value.ctx().make( op, value );
}

Expr operator!( const Expr &value )
{
    ASSERT( value.is_bool(), "logical negation requires a Boolean" );

    return value.ctx().make( Op::Not, value );
}

Expr operator-( const Expr &value )
{
    ASSERT( value.is_bv(), "arithmetic negation requires a bitvector" );

    return value.ctx().make( Op::Neg, value );
}

} // namespace sala::sym
