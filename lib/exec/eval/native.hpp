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

    if ( &left.ctx() != &right.ctx() )
        return {};

    const auto a = left.numeral_u64();
    const auto b = right.numeral_u64();
    if ( !a || !b )
        return {};

    const u64 mask = std::numeric_limits< u64 >::max() >> ( 64 - width );
    u64 value;
    auto result_width = width;
    switch ( opcode )
    {
        case Opcode::ADD: value = *a + *b; break;
        case Opcode::SUB: value = *a - *b; break;
        case Opcode::MUL: value = *a * *b; break;
        case Opcode::AND: value = *a & *b; break;
        case Opcode::OR:  value = *a | *b; break;
        case Opcode::XOR: value = *a ^ *b; break;
        case Opcode::DIV:
        case Opcode::REM:
        {
            const auto sign_bit = u64( 1 ) << ( width - 1 );
            const bool overflow = sign && *a == sign_bit && *b == mask;
            if ( *b == 0 || overflow )
                return {};

            const bool negative_left = sign && ( *a & sign_bit );
            const bool negative_right = sign && ( *b & sign_bit );
            const auto left_magnitude = negative_left
                ? ( u64( 0 ) - *a ) & mask : *a;
            const auto right_magnitude = negative_right
                ? ( u64( 0 ) - *b ) & mask : *b;

            if ( opcode == Opcode::DIV )
            {
                value = left_magnitude / right_magnitude;
                if ( negative_left != negative_right )
                    value = u64( 0 ) - value;
            }
            else
            {
                value = left_magnitude % right_magnitude;
                if ( negative_left )
                    value = u64( 0 ) - value;
            }

            break;
        }
        case Opcode::EQUAL:
        {
            value = *a == *b;
            result_width = 8;
            break;
        }
        case Opcode::UNEQUAL:
        {
            value = *a != *b;
            result_width = 8;
            break;
        }
        case Opcode::LESS:
        case Opcode::LESS_EQUAL:
        case Opcode::GREATER:
        case Opcode::GREATER_EQUAL:
        {
            const auto bias = sign ? u64( 1 ) << ( width - 1 ) : 0;
            const auto left_key = *a ^ bias;
            const auto right_key = *b ^ bias;

            switch ( opcode )
            {
                case Opcode::LESS:
                    value = left_key < right_key; break;
                case Opcode::LESS_EQUAL:
                    value = left_key <= right_key; break;
                case Opcode::GREATER:
                    value = left_key > right_key; break;
                case Opcode::GREATER_EQUAL:
                    value = left_key >= right_key; break;
                default: UNREACHABLE();
            }

            result_width = 8;
            break;
        }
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

    return left.ctx().bv_val( value & mask, result_width );
}

inline opt< Expr > native_resize( const Expr &value,
    u64 target, bool sign_extend )
{
    const auto source = value.width();
    const bool native_widths = source > 0 && source <= 64
        && target > 0 && target <= 64;
    if ( !native_widths )
        return {};

    const auto literal = value.numeral_u64();
    if ( !literal )
        return {};

    auto result = *literal;
    const bool negative = sign_extend && target > source
        && ( result & ( u64( 1 ) << ( source - 1 ) ) );
    if ( negative )
        result |= ~( std::numeric_limits< u64 >::max() >> ( 64 - source ) );

    const auto mask = std::numeric_limits< u64 >::max() >> ( 64 - target );
    return value.ctx().bv_val( result & mask, target );
}

} // namespace sala::sym::exec::eval
