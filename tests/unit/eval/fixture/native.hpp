#pragma once

#include "expr/fixture/helpers.hpp"
#include "exec/eval/native.hpp"

namespace sala::sym::test
{

struct NativeFixture : ExprHelpersFixture
{
    static Expr reference( Opcode opcode, bool sign, const Expr &a, const Expr &b )
    {
        switch ( opcode )
        {
            case Opcode::ADD: return a + b;
            case Opcode::SUB: return a - b;
            case Opcode::MUL: return a * b;
            case Opcode::AND: return a & b;
            case Opcode::OR: return a | b;
            case Opcode::XOR: return a ^ b;
            case Opcode::SHL: return shl( a, b );
            case Opcode::SHR: return sign ? ashr( a, b ) : lshr( a, b );
            case Opcode::DIV: return sign ? sdiv( a, b ) : udiv( a, b );
            case Opcode::REM: return sign ? srem( a, b ) : urem( a, b );
            case Opcode::EQUAL: return predicate( a == b );
            case Opcode::UNEQUAL: return predicate( a != b );
            case Opcode::LESS:
                return predicate( sign ? slt( a, b ) : ult( a, b ) );
            case Opcode::LESS_EQUAL:
                return predicate( sign ? sle( a, b ) : ule( a, b ) );
            case Opcode::GREATER:
                return predicate( sign ? sgt( a, b ) : ugt( a, b ) );
            case Opcode::GREATER_EQUAL:
                return predicate( sign ? sge( a, b ) : uge( a, b ) );

            default:
                throw std::logic_error( "not a native binary operation" );
        }
    }

    static Expr predicate( const Expr &condition )
    {
        auto &ctx = condition.ctx();
        return ite( condition, ctx.bv_one( 8 ), ctx.bv_zero( 8 ) );
    }

    Expr resize_reference( const Expr &value, u32 target, bool sign )
    {
        if ( target < value.width() )
            return value.extract( target - 1, 0 );

        if ( target == value.width() )
            return value;

        return sign ? sext( value, target - value.width() )
            : zext( value, target - value.width() );
    }

    bool rejected_division( Opcode opcode, bool sign,
        const Expr &a, const Expr &b )
    {
        if ( opcode != Opcode::DIV && opcode != Opcode::REM )
            return false;

        const auto sign_bit = u64( 1 ) << ( a.width() - 1 );
        const auto mask = std::numeric_limits< u64 >::max() >> ( 64 - a.width() );
        return b.numeral_u64() == 0
            || ( sign && a.numeral_u64() == sign_bit && b.numeral_u64() == mask );
    }
};

} // namespace sala::sym::test
