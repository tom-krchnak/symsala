#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/input.hpp"

#include <limits>
#include <string_view>


namespace sala::sym::test
{

SYMSALA_TEST( input_metadata )
{
    for_subtests( combinations( pointer_widths, input_cases ),
        [ & ]( u32 bits, const auto &entry )
    {
        const auto info = input_info( entry.type, bits );

        SYMSALA_CHECK_EQUAL( {
            .actual = std::string_view( info.c_type ),
            .expected = std::string_view( entry.c_type ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = info.width,
            .expected = entry.width( bits ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = info.is_signed,
            .expected = entry.is_signed,
        } );
    } );
}

SYMSALA_TEST( floating_metadata )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto single = input_info( InputType::Float, bits );
        const auto twice = input_info( InputType::Double, bits );

        SYMSALA_CHECK_EQUAL( {
            .actual = single.width,
            .expected = 32u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = twice.width,
            .expected = 64u,
        } );
        SYMSALA_CHECK( single.replayable );
        SYMSALA_CHECK( twice.replayable );
    } );
}

SYMSALA_TEST( exact_decimal_values )
{
    struct Case
    {
        ConcreteInput input;
        const char *expected;
    };
    constexpr auto max = std::numeric_limits< u64 >::max();
    const Case cases[] = {
        { { InputType::Char, 8, 0 }, "0" },
        { { InputType::Char, 8, 127 }, "127" },
        { { InputType::Char, 8, 128 }, "-128" },
        { { InputType::Char, 8, 255 }, "-1" },
        { { InputType::UChar, 8, 255 }, "255" },
        { { InputType::Bool, 8, 0 }, "0" },
        { { InputType::Bool, 8, 1 }, "1" },
        { { InputType::Float, 32, 0x80000000 }, "-0" },
        { { InputType::Double, 64, 0x3ff0000000000000 }, "1" },
        { { InputType::Short, 16, 32767 }, "32767" },
        { { InputType::Short, 16, 32768 }, "-32768" },
        { { InputType::Short, 16, 65535 }, "-1" },
        { { InputType::UShort, 16, 65535 }, "65535" },
        { { InputType::Int, 32, 0x7fffffff }, "2147483647" },
        { { InputType::Int, 32, 0x80000000 }, "-2147483648" },
        { { InputType::Int, 32, 0xffffffff }, "-1" },
        { { InputType::UInt, 32, 0xffffffff }, "4294967295" },
        { { InputType::Long, 32, 0x80000000 }, "-2147483648" },
        { { InputType::Long, 64, u64{ 1 } << 63 }, "-9223372036854775808" },
        { { InputType::Long, 64, max >> 1 }, "9223372036854775807" },
        { { InputType::Long, 64, max }, "-1" },
        { { InputType::ULong, 32, 0xffffffff }, "4294967295" },
        { { InputType::ULong, 64, max }, "18446744073709551615" },
        { { InputType::SizeT, 32, 0xffffffff }, "4294967295" },
        { { InputType::SizeT, 64, max }, "18446744073709551615" },
        { { InputType::ULongLong, 64, max }, "18446744073709551615" },
        { { InputType::UInt128, 128, 0, 0 }, "0" },
        { { InputType::UInt128, 128, 1, 0 }, "1" },
        { { InputType::UInt128, 128, max, 0 }, "18446744073709551615" },
        { { InputType::UInt128, 128, 0, 1 }, "18446744073709551616" },
        { { InputType::UInt128, 128, 0, u64{ 1 } << 63 },
            "170141183460469231731687303715884105728" },
        { { InputType::UInt128, 128, max, max },
            "340282366920938463463374607431768211455" },
    };

    for ( const auto &entry : cases )
    {
        subtest( entry.expected, [ & ]
        {
            const auto decimal = input_decimal( entry.input );

            SYMSALA_CHECK_EQUAL( {
                .actual = decimal,
                .expected = entry.expected,
            } );
        } );
    }
}

SYMSALA_TEST( invalid_input_values )
{
    const ConcreteInput invalid[] = {
        { InputType::Float, 32, u64{ 1 } << 32 },
        { InputType::Double, 64, 0, 1 },
        { InputType::Float, 32, 0x7fc00001 },
        { InputType::Double, 64, 0x7ff8000000000001 },
        { InputType::Int, 16, 1 },
        { InputType::UInt128, 64, 1 },
        { InputType::Long, 16, 1 },
        { InputType::ULong, 0, 1 },
        { InputType::SizeT, 128, 1 },
        { InputType::Bool, 8, 2 },
        { InputType::Char, 8, 256 },
        { InputType::UShort, 16, 65536 },
        { InputType::UInt, 32, u64{ 1 } << 32 },
        { InputType::ULongLong, 64, 0, 1 },
        { static_cast< InputType >( 999 ), 32, 0 },
    };

    for ( const auto &input : invalid )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            input_decimal( input ) );
    }
}

} // namespace sala::sym::test
