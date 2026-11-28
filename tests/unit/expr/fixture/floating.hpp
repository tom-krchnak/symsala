#pragma once

#include "expr/fixture/helpers.hpp"

#include <array>
#include <string_view>


namespace sala::sym::test
{

struct FloatFormat
{
    std::string_view name;
    u32 width;
    u32 exponent;
    u32 significand;
    u64 one;
    u64 infinity;

    u64 sign() const { return u64( 1 ) << ( width - 1 ); }
    u64 fraction( u32 bit ) const { return u64( 1 ) << bit; }
    u64 quiet_nan() const { return infinity | fraction( significand - 2 ); }
};

inline constexpr std::array float_formats =
{
    FloatFormat{ "f32", 32, 8, 24, 0x3f800000, 0x7f800000 },
    FloatFormat{ "f64", 64, 11, 53, 0x3ff0000000000000, 0x7ff0000000000000 },
};

struct FloatingFixture : ExprHelpersFixture
{
    explicit FloatingFixture( FloatFormat format ) : format( format ) {}

    FloatFormat format;

    Expr::Sort sort() { return ctx.fp_sort( format.exponent, format.significand ); }
    Expr bits( u64 raw ) { return ctx.bv_val( raw, format.width ); }
    Expr fp( u64 raw ) { return fp_from_bits( bits( raw ), sort() ); }
    Expr one() { return fp( format.one ); }
    Expr two() { return fp( format.one + format.fraction( format.significand - 1 ) ); }
    Expr half() { return fp( format.one - format.fraction( format.significand - 1 ) ); }

    void check_bits( ExprComparison comparison )
    {
        check( {
            .actual = fp_to_bits( comparison.actual ),
            .expected = comparison.expected,
        } );
    }
};

} // namespace sala::sym::test
