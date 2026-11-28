#include "exec/eval/eval.hpp"
#include "expr/context.hpp"

#include <limits>


namespace sala::sym::exec::eval
{

Expr::Sort Evaluator::floating_sort( u32 width )
{
    if ( width == 32 )
        return _ctx.fp_sort( 8, 24 );

    if ( width == 64 )
        return _ctx.fp_sort( 11, 53 );

    throw UNSUPPORTED( "floating-point width must be 32 or 64 bits" );
}

Expr Evaluator::floating_arithmetic( Opcode opcode,
    const Expr &lhs, const Expr &rhs )
{
    const auto sort = floating_sort( lhs.width() );
    const auto left = fp_from_bits( lhs, sort );
    const auto right = fp_from_bits( rhs, sort );

    const auto result = [ & ]() -> Expr
    {
        switch ( opcode )
        {
            case Opcode::ADD: return left + right;
            case Opcode::SUB: return left - right;
            case Opcode::MUL: return left * right;
            case Opcode::DIV: return left / right;
            default: UNREACHABLE();
        }
    }();

    return fp_to_bits( result ).simplify();
}

Expr Evaluator::floating_compare( const Instr &instr,
    const Expr &lhs, const Expr &rhs )
{
    const auto sort = floating_sort( lhs.width() );
    const auto left = fp_from_bits( lhs, sort );
    const auto right = fp_from_bits( rhs, sort );
    const auto nan = fp_is_nan( left ) || fp_is_nan( right );

    const auto compared = [ & ]() -> Expr
    {
        switch ( instr.opcode() )
        {
            case Opcode::EQUAL:         return fp_eq( left, right );
            case Opcode::UNEQUAL:       return !fp_eq( left, right );
            case Opcode::LESS:          return fp_lt( left, right );
            case Opcode::LESS_EQUAL:    return fp_le( left, right );
            case Opcode::GREATER:       return fp_gt( left, right );
            case Opcode::GREATER_EQUAL: return fp_ge( left, right );
            default: UNREACHABLE();
        }
    }();

    return instr.modifier() == Modifier::FLOATING_UNORDERED
        ? nan || compared
        : !nan && compared;
}

Expr Evaluator::integer_to_floating( const State &state,
    const Instr &instr, const Expr &value )
{
    const auto bytes = operand_size( state, instr, 0 );
    ASSERT( bytes > 0 && bytes <= std::numeric_limits< u32 >::max() / 8,
        "conversion destination width is invalid" );

    const auto target = floating_sort( bytes * 8 );

    return fp_to_bits( bv_to_fp( value, target,
        instr.modifier() == Modifier::SIGNED ) ).simplify();
}

FloatToInt Evaluator::floating_to_integer( const State &state,
    const Instr &instr, const Expr &value )
{
    const auto bytes = operand_size( state, instr, 0 );
    ASSERT( bytes > 0 && bytes <= std::numeric_limits< u32 >::max() / 8,
        "conversion destination width is invalid" );

    const u32 bits = bytes * 8;
    const auto source = value.width();
    const auto sort = floating_sort( source );
    const auto floating = fp_from_bits( value, sort );
    const auto integral = _ctx.make( Expr::Op::FpRound, floating );
    const bool sign = instr.modifier() == Modifier::SIGNED;
    const auto fraction = sort.significand_width() - 1;

    const u32 bias = source == 32 ? 127 : 1023;
    const u64 infinity = source == 32 ? 0x7f800000ULL : 0x7ff0000000000000ULL;
    const u64 sign_bit = u64( 1 ) << ( source - 1 );
    const u32 power = sign ? bits - 1 : bits;
    const u64 upper_bits = power >= bias + 1
        ? infinity
        : u64( bias + power ) << fraction;

    const auto from_bits = [ & ]( u64 raw )
    {
        return fp_from_bits( _ctx.bv_val( raw, source ), sort );
    };
    const auto upper = from_bits( upper_bits );
    const auto lower = from_bits( sign ? upper_bits | sign_bit : 0 );

    const auto finite = fp_gt( integral, from_bits( infinity | sign_bit ) )
        && fp_lt( integral, from_bits( infinity ) );
    const auto valid = finite && fp_ge( integral, lower )
        && fp_lt( integral, upper );

    return { destination_address( state, instr ), bytes,
        fp_to_bv( floating, bits, sign ), valid.simplify() };
}

} // namespace sala::sym::exec::eval
