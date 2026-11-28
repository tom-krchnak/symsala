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
        Opcode::AND, Opcode::OR, Opcode::XOR, Opcode::SHL, Opcode::SHR };
    constexpr std::array signs{ false, true };
    constexpr std::array< u64, 8 > values{ 0, 1, 2, 31, 63, 64,
        u64( 1 ) << 63, std::numeric_limits< u64 >::max() };
    for_subtests( combinations( widths, operations, signs, values, values ),
        [ & ]( u32 width, Opcode opcode, bool sign, u64 a, u64 b )
    {
        const auto left = f.bv( a, width );
        const auto right = f.bv( b, width );
        const auto value = exec::eval::native_binary( opcode, sign, left, right );
        SYMSALA_CHECK( value );
        SYMSALA_CHECK( value->is_numeral() );
        SYMSALA_CHECK( value->numeral_u64()
            == f.reference( opcode, sign, left, right ).simplify().numeral_u64() );
    } );
}

SYMSALA_TEST( generic_fallback )
{
    NativeFixture f;
    const auto a = f.ctx.fresh( "a", f.ctx.bv_sort( 64 ) );
    const auto b = f.bv( 1, 64 );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, a, b ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, b, a ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::DIV, false, b, b ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::REM, false, b, b ) );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, b, f.bv( 1, 8 ) ) );
    const auto wide = f.ctx.bv_one( 128 );
    SYMSALA_CHECK( !exec::eval::native_binary( Opcode::ADD, false, wide, wide ) );
}

} // namespace sala::sym::test
