#pragma once

#include "expr/context.hpp"


namespace sala::sym::exec
{

inline Expr floating_class( const Expr &bits, u32 mask )
{
    ASSERT( bits.is_bv() && ( bits.width() == 32 || bits.width() == 64 ) );
    ASSERT( mask <= 0x3ff );

    auto &ctx = bits.ctx();
    const auto width = bits.width();
    const u32 fraction_width = width == 32 ? 23 : 52;
    const auto exponent_width = width - fraction_width - 1;
    const auto negative = bits.extract( width - 1, width - 1 ) == ctx.bv_one( 1 );
    const auto fraction_zero = bits.extract( fraction_width - 1, 0 )
        == ctx.bv_zero( fraction_width );
    const auto exponent = bits.extract( width - 2, fraction_width );
    const auto flag = [ & ]( u32 value ) { return ctx.bv_val( value, 32 ); };

    const auto quiet = bits.extract( fraction_width - 1, fraction_width - 1 )
        == ctx.bv_one( 1 );
    const auto nan_class = ite( quiet, flag( 2 ), flag( 1 ) );
    const auto infinity_class = ite( negative, flag( 4 ), flag( 512 ) );
    const auto normal_class = ite( negative, flag( 8 ), flag( 256 ) );
    const auto subnormal_class = ite( negative, flag( 16 ), flag( 128 ) );
    const auto zero_class = ite( negative, flag( 32 ), flag( 64 ) );
    const auto category = ite( exponent == ctx.bv_ones( exponent_width ),
        ite( fraction_zero, infinity_class, nan_class ),
        ite( exponent == ctx.bv_zero( exponent_width ),
            ite( fraction_zero, zero_class, subnormal_class ), normal_class ) );

    const auto selected = ( category & flag( mask ) ) != flag( 0 );
    return ite( selected, ctx.bv_one( 8 ), ctx.bv_zero( 8 ) ).simplify();
}

} // namespace sala::sym::exec
