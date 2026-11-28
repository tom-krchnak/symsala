#include "exec/eval/eval.hpp"
#include "expr/context.hpp"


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

} // namespace sala::sym::exec::eval
