#pragma once

#include "expr/context.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>


namespace sala::sym::exec::query_ranges
{

struct SignedBounds
{
    Expr variable;
    std::int64_t lower;
    std::int64_t upper;
};

namespace detail
{

using Wide = __int128_t;
using Op = Expr::Op;

inline u32 width( const Expr &term )
{
    return term.is_bv() ? term.width() : 0;
}

inline Wide minimum( u32 bits )
{
    return -( Wide( 1 ) << ( bits - 1 ) );
}

inline Wide maximum( u32 bits )
{
    return ( Wide( 1 ) << ( bits - 1 ) ) - 1;
}

struct AffineRange
{
    Expr variable;
    Wide offset = 0;
    Wide lower = 0;
    Wide upper = 0;
};

inline opt< AffineRange > affine_range( const Expr &term,
    u32 &budget, u32 depth = 0 )
{
    if ( budget == 0 || depth > 32 )
        return {};

    --budget;
    const auto bits = width( term );
    if ( bits == 0 || bits > 64 )
        return {};

    if ( term.is_numeral() )
    {
        const auto value = term.numeral_u64();
        if ( !value )
            return {};

        Wide signed_value = *value;
        if ( *value & ( u64( 1 ) << ( bits - 1 ) ) )
            signed_value -= Wide( 1 ) << bits;

        return AffineRange{ {}, signed_value, signed_value, signed_value };
    }

    const auto op = term.op();
    const auto count = term.child_count();
    if ( op == Op::Symbol && count == 0 )
        return AffineRange{ term, 0, minimum( bits ), maximum( bits ) };

    if ( op == Op::SExt && count == 1 )
        return affine_range( term.child( 0 ), budget, depth + 1 );

    if ( op == Op::Concat && count >= 2 )
    {
        const auto base = term.child( count - 1 );
        const auto base_bits = width( base );
        if ( base_bits == 0 )
            return {};

        for ( u32 i = 0; i + 1 < count; ++i )
        {
            if ( budget == 0 )
                return {};

            --budget;
            const auto bit = term.child( i );
            const bool invalid_sign_bit = bit.op() != Op::Extract
                || width( bit ) != 1 || bit.child_count() != 1
                || !bit.child( 0 ).identical( base )
                || bit.parameter( 0 ) != base_bits - 1
                || bit.parameter( 1 ) != base_bits - 1;

            if ( invalid_sign_bit )
                return {};
        }

        return affine_range( base, budget, depth + 1 );
    }

    if ( op != Op::Add || count == 0 )
        return {};

    AffineRange sum;
    for ( u32 i = 0; i < count; ++i )
    {
        const auto part = affine_range( term.child( i ), budget, depth + 1 );
        const bool invalid_part = !part
            || ( sum.variable.valid() && part->variable.valid() );
        if ( invalid_part )
            return {};

        if ( part->variable.valid() )
            sum.variable = part->variable;

        sum.offset += part->offset;
        sum.lower += part->lower;
        sum.upper += part->upper;
    }

    const bool may_wrap = sum.lower < minimum( bits )
        || sum.upper > maximum( bits );
    if ( may_wrap )
        return {};

    return sum;
}

inline u64 integer_sqrt( u64 value )
{
    u64 lower = 0;
    u64 upper = u64( 1 ) << 32;

    while ( lower + 1 < upper )
    {
        const auto middle = lower + ( upper - lower ) / 2;
        if ( Wide( middle ) * middle <= value )
            lower = middle;
        else
            upper = middle;
    }

    return lower;
}

} // namespace detail

inline opt< SignedBounds > square_bounds( const Expr &condition )
{
    using namespace detail;
    Expr relation = condition;
    auto op = relation.op();
    bool negated = false;

    if ( op == Op::Not && relation.child_count() == 1 )
    {
        negated = true;
        relation = relation.child( 0 );
        op = relation.op();
    }

    const bool reversed = op == Op::Sgt || op == Op::Sge;

    const bool unsupported_relation = ( op != Op::Slt
        && op != Op::Sle && !reversed ) || relation.child_count() != 2;
    if ( unsupported_relation )
        return {};

    const auto square = relation.child( negated != reversed ? 1 : 0 );
    const auto rhs = relation.child( negated != reversed ? 0 : 1 );

    const bool invalid_square = square.op() != Op::Mul || square.child_count() != 2
        || !square.child( 0 ).identical( square.child( 1 ) );
    if ( invalid_square )
        return {};

    u32 budget = 256;
    const auto operand = affine_range( square.child( 0 ), budget );
    const auto limit = affine_range( rhs, budget );
    const auto bits = width( square );

    const bool unsupported_range = !operand || !limit
        || !operand->variable.valid() || bits == 0 || bits > 64;
    if ( unsupported_range )
        return {};

    const auto greatest_square = std::max( operand->lower * operand->lower,
        operand->upper * operand->upper );

    if ( greatest_square > maximum( bits ) )
        return {};

    const bool strict = negated ? op == Op::Sle || op == Op::Sge
        : op == Op::Slt || op == Op::Sgt;
    const auto upper_square = limit->upper - ( strict ? 1 : 0 );

    if ( upper_square < 0 )
        return {};

    const Wide magnitude = integer_sqrt( static_cast< u64 >( upper_square ) );
    const auto variable_bits = width( operand->variable );
    const auto lower = std::max( minimum( variable_bits ),
        -magnitude - operand->offset );
    const auto upper = std::min( maximum( variable_bits ),
        magnitude - operand->offset );

    if ( lower > upper )
        return {};

    return SignedBounds{ operand->variable,
        static_cast< std::int64_t >( lower ),
        static_cast< std::int64_t >( upper ) };
}

namespace detail
{

template< typename Emit >
void square_facts( const Expr &condition, Emit &emit, u32 &budget, u32 depth )
{
    if ( budget == 0 || depth > 8 )
        return;

    --budget;
    if ( condition.op() == Op::And )
    {
        const auto count = condition.child_count();
        for ( u32 i = 0; i < count && budget != 0; ++i )
            square_facts( condition.child( i ), emit, budget, depth + 1 );

        return;
    }

    const auto bounds = square_bounds( condition );
    if ( !bounds )
        return;

    auto &ctx = condition.ctx();
    const auto &variable = bounds->variable;
    const auto bits = variable.width();
    if ( bounds->lower > minimum( bits ) )
        emit( ctx.bv_val( static_cast< u64 >( bounds->lower ), bits ) <= variable );

    if ( bounds->upper < maximum( bits ) )
        emit( variable <= ctx.bv_val( static_cast< u64 >( bounds->upper ), bits ) );
}

struct Product
{
    std::array< Expr, 16 > factors{};
    u32 count = 0;
    u64 coefficient = 1;
};

inline bool product( const Expr &term, Product &result, u32 bits,
    u32 &budget, u32 depth = 0 )
{
    if ( budget == 0 || depth > 16 )
        return false;

    --budget;
    if ( term.op() == Op::Mul )
    {
        const auto count = term.child_count();
        if ( count == 0 )
            return false;

        for ( u32 i = 0; i < count; ++i )
        {
            if ( !product( term.child( i ), result, bits, budget, depth + 1 ) )
                return false;
        }

        return true;
    }

    if ( term.is_numeral() )
    {
        const auto value = term.numeral_u64();
        if ( !value )
            return false;

        result.coefficient *= *value;
        if ( bits < 64 )
            result.coefficient &= ( u64( 1 ) << bits ) - 1;

        return true;
    }

    if ( result.count == result.factors.size() )
        return false;

    result.factors[ result.count++ ] = term;
    return true;
}

inline bool same_factors( const Product &left, const Product &right )
{
    if ( left.count != right.count )
        return false;

    std::array< bool, 16 > used{};
    for ( u32 i = 0; i < left.count; ++i )
    {
        u32 j = 0;
        while ( j < right.count && ( used[ j ]
                || !left.factors[ i ].identical( right.factors[ j ] ) ) )
            ++j;

        if ( j == right.count )
            return false;

        used[ j ] = true;
    }

    return true;
}

inline opt< Expr > scaled_equality( const Expr &equality, const Expr &left,
    const Expr &right, const Expr *correction = nullptr )
{
    const auto bits = width( left );
    const bool invalid_widths = bits < 2 || bits > 64 || width( right ) != bits
        || ( correction && width( *correction ) != bits );
    if ( invalid_widths )
        return {};

    u32 budget = 128;
    Product lhs, rhs, correction_product;

    const bool unmatched_products = !product( left, lhs, bits, budget )
        || !product( right, rhs, bits, budget ) || lhs.count != rhs.count
        || lhs.coefficient == 0 || ( correction
            && !product( *correction, correction_product, bits, budget ) );
    if ( unmatched_products )
        return {};

    for ( u32 i = 0; i < lhs.count; ++i )
    {
        const auto &quotient = lhs.factors[ i ];
        if ( quotient.op() != Op::SDiv || quotient.child_count() != 2 )
            continue;

        const auto divisor = quotient.child( 1 );
        const auto value = divisor.is_numeral()
            ? divisor.numeral_u64()
            : opt< u64 >{};
        const bool unsupported_divisor = !value || *value < 2
            || Wide( *value ) > maximum( bits ) || lhs.coefficient % *value != 0
            || lhs.coefficient / *value != rhs.coefficient;
        if ( unsupported_divisor )
            continue;

        const auto numerator = quotient.child( 0 );
        auto expected = lhs;
        expected.factors[ i ] = numerator;

        if ( correction )
        {
            if ( numerator.op() != Op::Add || numerator.child_count() != 2 )
                continue;

            auto offset_ast = numerator.child( 0 );
            auto base = numerator.child( 1 );
            if ( !offset_ast.is_numeral() )
                std::swap( offset_ast, base );

            const auto offset = offset_ast.is_numeral()
                ? offset_ast.numeral_u64() : opt< u64 >{};
            if ( !offset )
                continue;

            auto coefficient = u64( 0 ) - rhs.coefficient * *offset;
            if ( bits < 64 )
                coefficient &= ( u64( 1 ) << bits ) - 1;

            if ( correction_product.coefficient != coefficient )
                continue;

            auto correction_factors = lhs;
            correction_factors.factors[ i ] = std::move( correction_factors
                .factors[ --correction_factors.count ] );

            if ( !same_factors( correction_factors, correction_product ) )
                continue;

            expected.factors[ i ] = base;
        }

        if ( !same_factors( expected, rhs ) )
            continue;

        auto &ctx = equality.ctx();
        Expr residual = srem( numerator, divisor );
        if ( rhs.coefficient != 1 )
            residual = ctx.bv_val( rhs.coefficient, bits ) * residual;

        for ( u32 j = 0; j < lhs.count; ++j )
        {
            if ( j != i )
                residual = residual * lhs.factors[ j ];
        }

        return residual == ctx.bv_zero( bits );
    }

    return {};
}

inline opt< Expr > scaled_side( const Expr &equality,
    const Expr &left, const Expr &right )
{
    if ( left.op() != Op::Add || left.child_count() != 2 )
        return scaled_equality( equality, left, right );

    const auto first = left.child( 0 );
    const auto second = left.child( 1 );

    auto result = scaled_equality( equality, first, right, &second );
    if ( !result )
        result = scaled_equality( equality, second, right, &first );

    return result;
}

} // namespace detail

template< typename Emit >
void for_square_facts( const Expr &condition, Emit &&emit )
{
    u32 budget = 64;
    detail::square_facts( condition, emit, budget, 0 );
}

inline Expr normalize_div_eq( const Expr &condition )
{
    const bool negated = condition.op() == Expr::Op::Not
        && condition.child_count() == 1;
    const auto equality = negated ? condition.child( 0 ) : condition;

    if ( equality.op() != Expr::Op::Eq || equality.child_count() != 2 )
        return condition;

    const auto first = equality.child( 0 );
    const auto second = equality.child( 1 );
    auto replacement = detail::scaled_side( equality, first, second );

    if ( !replacement )
        replacement = detail::scaled_side( equality, second, first );

    if ( !replacement )
        return condition;

    return negated ? !*replacement : *replacement;
}

} // namespace sala::sym::exec::query_ranges
