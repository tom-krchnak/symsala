#include "fixture/floating_conversion.hpp"
#include "fixture/combinations.hpp"

#include <cstdint>


namespace sala::sym::test
{

SYMSALA_TEST( float_to_integer )
{
    const std::array sizes = { 1u, 2u, 4u, 8u, 16u };
    const std::array signs = { false, true };

    for_subtests( combinations( pointer_widths, float_formats, sizes, signs ),
        [ & ]( u32 pointer_bits, FloatFormat format, u32 bytes, bool sign )
    {
        const auto half = format.fraction( format.significand - 2 );
        struct Case
        {
            std::string_view name;
            u64 raw;
            std::int64_t expected;
            u32 signed_bits;
            u32 unsigned_bits;
        };
        const std::array cases =
        {
            Case{ "zero", 0, 0, 1, 1 },
            Case{ "negative_zero", format.sign(), 0, 1, 1 },
            Case{ "positive_fraction", format.one + half, 1, 2, 1 },
            Case{ "negative_fraction", ( format.one - half ) | format.sign(), 0, 1, 1 },
            Case{ "negative_one", ( format.one + half ) | format.sign(), -1, 1, 0 },
            Case{ "signed_lower_fraction", format.width == 32
                ? 0xc300c000ULL : 0xc060180000000000ULL, -128, 8, 0 },
            Case{ "signed_upper", format.width == 32
                ? 0x43000000ULL : 0x4060000000000000ULL, 128, 9, 8 },
            Case{ "unsigned_upper_fraction", format.width == 32
                ? 0x437fc000ULL : 0x406ff80000000000ULL, 255, 9, 8 },
            Case{ "unsigned_upper", format.width == 32
                ? 0x43800000ULL : 0x4070000000000000ULL, 256, 10, 9 },
            Case{ "infinity", format.infinity, 0, 0, 0 },
            Case{ "negative_infinity", format.infinity | format.sign(), 0, 0, 0 },
            Case{ "nan", format.quiet_nan(), 0, 0, 0 },
            Case{ "signaling_nan", format.infinity | 1, 0, 0, 0 },
        };

        for_subtests( combinations( cases ),
            [ & ]( const Case &entry )
        {
            FloatingConversionFixture f( pointer_bits );

            const auto slot = f.conversion( Opcode::F2I, entry.raw,
                format.width / 8, bytes, sign );
            const auto required = sign ? entry.signed_bits : entry.unsigned_bits;
            const bool valid = required != 0 && bytes * 8 >= required;
            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = valid
                    ? exec::RunResult::Exhausted
                    : exec::RunResult::Incomplete,
            } );

            if ( valid )
                f.check_completed();
            else
            {
                f.check_incomplete();
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.instr,
                    .expected = 1u,
                } );
            }

            const auto actual = f.result_value( f.state(), slot, bytes );
            auto &ctx = actual.ctx();
            const auto expected = valid ? static_cast< u64 >( entry.expected ) : 55;
            const auto value = bytes > 8 && valid && entry.expected < 0
                ? sext( ctx.bv_val( expected, 64 ), bytes * 8 - 64 )
                : ctx.bv_val( expected, bytes * 8 );

            SYMSALA_CHECK( ( actual == value ).simplify().is_true() );
        } );
    } );
}

SYMSALA_TEST( integer_to_float )
{
    const std::array signs = { false, true };

    for_subtests( combinations( pointer_widths, float_formats, signs ),
        [ & ]( u32 pointer_bits, FloatFormat format, bool sign )
    {
        const auto unit = format.fraction( format.significand - 1 );
        struct Case
        {
            std::string_view name;
            u32 bytes;
            u64 raw;
            u64 expected;
        };
        const std::array cases =
        {
            Case{ "zero", 1, 0, 0 },
            Case{ "one", 1, 1, format.one },
            Case{ "two", 2, 2, format.one + unit },
            Case{ "byte_sign", 1, 0x80,
                ( format.one + 7 * unit ) | ( sign ? format.sign() : 0 ) },
            Case{ "all_bits", 8, ~u64( 0 ), sign
                ? format.one | format.sign() : format.one + 64 * unit },
            Case{ "wide_positive", 16, ~u64( 0 ), format.one + 64 * unit },
            Case{ "rounding", 8, ( u64( 1 ) << format.significand ) + 3,
                format.one + format.significand * unit + 2 },
        };
        for_subtests( combinations( cases ),
            [ & ]( const Case &entry )
        {
            FloatingConversionFixture f( pointer_bits );

            const auto slot = f.conversion( Opcode::I2F, entry.raw,
                entry.bytes, format.width / 8, sign );
            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_value( f.state(), slot,
                    format.width / 8 ).numeral_u64(),
                .expected = entry.expected,
            } );
        } );
    } );
}

SYMSALA_TEST( wide_integer_to_float )
{
    const std::array signs = { false, true };

    for_subtests( combinations( pointer_widths, float_formats, signs ),
        [ & ]( u32 pointer_bits, FloatFormat format, bool sign )
    {
        FloatingConversionFixture f( pointer_bits );

        const auto main = f.function( "main" );
        const auto input = f.wide_constant( ~u64( 0 ), ~u64( 0 ) );
        const auto slot = f.global( format.width / 8 );
        f.emit( main, 0, Opcode::I2F, "sc", { slot, input }, sign ? "s" : "u" );
        f.emit( main, 0, Opcode::RET );
        const auto expected = sign
            ? format.one | format.sign()
            : format.width == 32
                ? format.infinity
                : format.one + 128 * format.fraction( format.significand - 1 );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.result_value( f.state(), slot,
                format.width / 8 ).numeral_u64(),
            .expected = expected,
        } );
    } );
}

SYMSALA_TEST( wide_integer_bounds )
{
    const std::array signs = { false, true };
    const std::array negative = { false, true };
    const std::array sizes = { 16u, 32u, 256u };

    for_subtests( combinations( pointer_widths, float_formats, signs, negative, sizes ),
        [ & ]( u32 pointer_bits, FloatFormat format, bool sign, bool negate, u32 bytes )
    {
        FloatingConversionFixture f( pointer_bits );

        const auto raw = ( format.infinity - 1 ) | ( negate ? format.sign() : 0 );
        const auto slot = f.conversion( Opcode::F2I, raw, format.width / 8, bytes, sign );
        const auto exponent = format.width == 32 ? 128u : 1024u;
        const bool valid = ( sign || !negate ) && bytes * 8 >= exponent + sign;
        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = valid
                ? exec::RunResult::Exhausted
                : exec::RunResult::Incomplete,
        } );

        if ( valid )
            f.check_completed();
        else
            f.check_incomplete();

        const auto actual = f.result_value( f.state(), slot, bytes );
        if ( valid )
        {
            auto &ctx = actual.ctx();
            const auto leading = ctx.bv_ones( format.significand );
            const auto magnitude = concat( leading,
                ctx.bv_zero( exponent - format.significand ) );
            const auto extended = zext( magnitude, bytes * 8 - exponent );

            SYMSALA_CHECK( ( actual == ( negate ? -extended : extended ) )
                .simplify().is_true() );
        }
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.numeral_u64(),
                .expected = 55u,
            } );
        }
    } );
}

SYMSALA_TEST( wide_nonfinite_rejected )
{
    const std::array signs = { false, true };
    const std::array sizes = { 16u, 32u, 256u };

    for_subtests( combinations( pointer_widths, float_formats, signs, sizes ),
        [ & ]( u32 pointer_bits, FloatFormat format, bool sign, u32 bytes )
    {
        const std::array patterns = { format.infinity,
            format.infinity | format.sign(), format.quiet_nan() };

        for_subtests( combinations( patterns ),
            [ & ]( u64 raw )
        {
            FloatingConversionFixture f( pointer_bits );

            const auto slot = f.conversion( Opcode::F2I, raw,
                format.width / 8, bytes, sign );
            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Incomplete,
            } );
            f.check_incomplete();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_value( f.state(), slot, bytes ).numeral_u64(),
                .expected = 55u,
            } );
        } );
    } );
}

SYMSALA_TEST( symbolic_validity_forks )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 pointer_bits )
    {
        FloatingConversionFixture f( pointer_bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { 4, ptr, 4, 1 } );
        const auto input = f.external( "__VERIFIER_nondet_uint", { ptr } );
        const auto output = f.global( 1 );
        const auto marker = f.constant( 55, 1 );
        const auto mask = f.constant( 1, 4 );
        const auto one_half = f.constant( 0x3fc00000, 4 );
        const auto delta = f.constant( 0x7fc00000 - 0x3fc00000, 4 );
        const auto one = f.constant( 1, 1 );
        const auto bad = f.block( main );
        const auto good = f.block( main );

        f.emit( main, 0, Opcode::COPY, "sc", { output, marker } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::AND, "llc", { 0, 0, mask } );
        f.emit( main, 0, Opcode::MUL, "llc", { 2, 0, delta }, "u" );
        f.emit( main, 0, Opcode::ADD, "llc", { 2, 2, one_half }, "u" );
        f.emit( main, 0, Opcode::F2I, "sl", { output, 2 }, "s" );
        f.emit( main, 0, Opcode::EQUAL, "lsc", { 3, output, one }, "u" );
        f.emit( main, 0, Opcode::BRANCH, "l", { 3 } );
        f.program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( bad );
        f.program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( good );
        f.emit( main, bad, Opcode::__INVALID__ );
        f.emit( main, good, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Incomplete,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );

        unsigned completed = 0;
        unsigned invalid = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            if ( state.status() == exec::State::Status::Completed )
            {
                ++completed;
                SYMSALA_CHECK( state.frames.empty() );
            }
            else
            {
                ++invalid;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Incomplete,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().loc.instr,
                    .expected = 6u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.result_value( state, output, 1 ).numeral_u64(),
                    .expected = 55u,
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = invalid,
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
