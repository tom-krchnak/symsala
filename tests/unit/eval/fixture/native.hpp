#pragma once

#include "expr/fixture/helpers.hpp"
#include "exec/eval/native.hpp"

namespace sala::sym::test
{

struct NativeFixture : ExprHelpersFixture
{
    Expr reference( Opcode opcode, bool sign, const Expr &a, const Expr &b )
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
            default: throw std::logic_error( "not a native binary operation" );
        }
    }
};

} // namespace sala::sym::test
