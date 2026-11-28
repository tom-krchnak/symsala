#pragma once

#include "core/program.hpp"
#include "expr/context.hpp"

#include <limits>


namespace sala::sym::exec::eval
{

inline opt< Expr > native_binary( Opcode opcode, bool sign,
    const Expr &left, const Expr &right )
{
    const auto width = left.width();
    if ( width == 0 || width > 64 || right.width() != width )
        return {};

    const auto a = left.numeral_u64();
    const auto b = right.numeral_u64();
    if ( !a || !b )
        return {};

    const u64 mask = std::numeric_limits< u64 >::max() >> ( 64 - width );
    u64 value;
    switch ( opcode )
    {
        case Opcode::ADD: value = *a + *b; break;
        case Opcode::SUB: value = *a - *b; break;
        case Opcode::MUL: value = *a * *b; break;
        case Opcode::AND: value = *a & *b; break;
        case Opcode::OR:  value = *a | *b; break;
        case Opcode::XOR: value = *a ^ *b; break;
        case Opcode::SHL: value = *b >= width ? 0 : *a << *b; break;
        case Opcode::SHR:
        {
            const bool negative = sign && ( *a & ( u64( 1 ) << ( width - 1 ) ) );
            if ( *b >= width )
                value = negative ? mask : 0;
            else if ( *b == 0 )
                value = *a;
            else
            {
                value = *a >> *b;
                if ( negative )
                    value |= mask ^ ( mask >> *b );
            }

            break;
        }
        default: return {};
    }

    return left.ctx().bv_val( value & mask, width );
}

} // namespace sala::sym::exec::eval
