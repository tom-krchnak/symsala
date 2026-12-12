#pragma once

#include "core/program.hpp"
#include "expr/expr.hpp"


namespace sala::sym::exec::eval
{

inline Expr integer_binary( Opcode opcode, bool sign,
    const Expr &left, const Expr &right )
{
    switch ( opcode )
    {
        case Opcode::ADD: return left + right;
        case Opcode::SUB: return left - right;
        case Opcode::MUL: return left * right;
        case Opcode::AND: return left & right;
        case Opcode::OR:  return left | right;
        case Opcode::XOR: return left ^ right;
        case Opcode::SHL: return shl( left, right );
        case Opcode::SHR: return sign ? ashr( left, right ) : lshr( left, right );
        default: UNREACHABLE();
    }
}

inline Expr integer_compare( Opcode opcode, bool sign,
    const Expr &left, const Expr &right )
{
    switch ( opcode )
    {
        case Opcode::EQUAL:         return left == right;
        case Opcode::UNEQUAL:       return left != right;
        case Opcode::LESS:          return sign ? slt( left, right ) : ult( left, right );
        case Opcode::LESS_EQUAL:    return sign ? sle( left, right ) : ule( left, right );
        case Opcode::GREATER:       return sign ? sgt( left, right ) : ugt( left, right );
        case Opcode::GREATER_EQUAL: return sign ? sge( left, right ) : uge( left, right );
        default: UNREACHABLE();
    }
}

inline Expr resize( const Expr &value, u32 target, bool sign_extend )
{
    const auto source = value.width();
    if ( target < source )
        return value.extract( target - 1, 0 );

    if ( target > source )
    {
        return sign_extend
            ? sext( value, target - source )
            : zext( value, target - source );
    }

    return value;
}

} // namespace sala::sym::exec::eval
