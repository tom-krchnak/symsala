#include "framework.hpp"
#include "fixture/native.hpp"
#include "fixture/combinations.hpp"

#include <array>
#include <limits>

namespace sala::sym::test
{

SYMSALA_TEST( exact_bv_results )
{
    NativeFixture f;
    constexpr std::array widths{ 1u, 7u, 8u, 16u, 31u, 32u, 63u, 64u };
    constexpr std::array operations{ Opcode::ADD, Opcode::SUB, Opcode::MUL,
        Opcode::AND, Opcode::OR, Opcode::XOR, Opcode::SHL, Opcode::SHR,
        Opcode::DIV, Opcode::REM, Opcode::EQUAL, Opcode::UNEQUAL, Opcode::LESS,
        Opcode::LESS_EQUAL, Opcode::GREATER, Opcode::GREATER_EQUAL };
    constexpr std::array signs{ false, true };
    constexpr std::array< u64, 8 > values{ 0, 1, 2, 31, 63, 64,
        u64( 1 ) << 63, std::numeric_limits< u64 >::max() };
    for_subtests( combinations( widths, operations, signs, values, values ),
        [ & ]( u32 width, Opcode opcode, bool sign, u64 a, u64 b )
    {
        const auto left = f.bv( a, width );
        const auto right = f.bv( b, width );
        const auto value = exec::eval::native_binary( opcode, sign, left, right );
        if ( f.rejected_division( opcode, sign, left, right ) )
        {
            SYMSALA_CHECK( !value );
            return;
        }

        SYMSALA_CHECK( value );
        SYMSALA_CHECK( value->is_numeral() );

        const auto expected = f.reference( opcode, sign, left, right ).simplify();
        SYMSALA_CHECK( value->width() == expected.width() );
        SYMSALA_CHECK( value->numeral_u64() == expected.numeral_u64() );
    } );
}

SYMSALA_TEST( generic_fallback )
{
    NativeFixture f;
    const auto a = f.ctx.fresh( "a", f.ctx.bv_sort( 64 ) );
    const auto b = f.bv( 1, 64 );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, a, b ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, b, a ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::DIV, false, a, b ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::REM, false, b, a ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::NOP, false, b, b ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, b, f.bv( 1, 8 ) ) );
    const auto wide = f.ctx.bv_one( 128 );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, wide, wide ) );

    smt::Context other( smt::ProviderKind::Z3 );
    const auto foreign = other.terms().bv_val( 1, 64 );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::EQUAL, false, b, foreign ) );
}

SYMSALA_TEST( literal_resize_results )
{
    NativeFixture f;
    constexpr std::array widths{ 1u, 7u, 8u, 16u, 31u, 32u, 63u, 64u };
    constexpr std::array signs{ false, true };

    for_subtests( combinations( widths, widths, signs ),
        [ & ]( u32 source, u32 target, bool sign )
    {
        const auto sign_bit = u64( 1 ) << ( source - 1 );
        const std::array literals{ u64( 0 ), u64( 1 ), sign_bit - 1, sign_bit,
            std::numeric_limits< u64 >::max() };

        for ( const auto literal : literals )
        {
            const auto value = f.bv( literal, source );
            const auto resized = exec::eval::native_resize( value, target, sign );
            const auto expected = f.resize_reference( value, target, sign ).simplify();

            SYMSALA_CHECK( resized );
            SYMSALA_CHECK( resized->width() == target );
            SYMSALA_CHECK( resized->numeral_u64() == expected.numeral_u64() );
        }
    } );
}

SYMSALA_TEST( resize_fallback )
{
    NativeFixture f;
    const auto symbolic = f.ctx.fresh( "value", f.ctx.bv_sort( 64 ) );
    const auto narrow = f.bv( 1, 64 );
    const auto wide = f.ctx.bv_one( 128 );

    SYMSALA_CHECK( !exec::eval::native_resize( symbolic, 32, false ) );
    SYMSALA_CHECK( !exec::eval::native_resize( wide, 8, false ) );
    SYMSALA_CHECK( !exec::eval::native_resize( narrow, 128, true ) );
    SYMSALA_CHECK( !exec::eval::native_resize( narrow, 0, false ) );
}

} // namespace sala::sym::test
