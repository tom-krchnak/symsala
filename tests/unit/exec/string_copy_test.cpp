#include "fixture/strings.hpp"
#include "fixture/combinations.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( copy_and_padding )
{
    constexpr std::array widths = { 32u, 64u };
    constexpr std::array modes = { false, true };
    constexpr std::array bounds = { 0u, 1u, 2u, 5u };

    for_subtests( combinations( widths, modes, bounds ),
        [ & ]( u32 bits, bool bounded, u64 bound )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( bounded ? "strncpy" : "strcpy" );
        const auto source = f.text( "ab" );
        const auto destination = f.global( 8 );
        const auto result_slot = f.global( ptr );
        const auto initial = f.constant( 0xccccccccccccccccULL, 8 );
        const auto count = f.constant( bound, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { destination, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, destination } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, source } );
        if ( bounded )
            f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 2, count } );
        else
            f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 2 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK( !f.state().external );
        const auto base = *f.state().globals().statics[ destination ].numeral_u64();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = base,
        } );
        const auto length = bounded ? bound : 3;
        for ( u64 i = 0; i < 8; ++i )
        {
            const auto byte = f.storage( f.state() ).read( base + i );
            const auto value = i >= length
                ? 0xccu
                : i < 2
                    ? static_cast< u32 >( 'a' + i )
                    : 0u;
            SYMSALA_CHECK( byte.initialized.is_true() );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.value.numeral_u64(),
                .expected = value,
            } );
        }
    } );
}

SYMSALA_TEST( zero_bound )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto function = f.string_function( "strncpy" );
        const auto result_slot = f.global( ptr );
        const auto zero = f.constant( 0, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::CALL, "flccc", { function, 0, zero, zero, zero } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( no_read_after_bound_or_nul )
{
    constexpr std::array widths = { 32u, 64u };
    constexpr std::array modes = { false, true };

    for_subtests( combinations( widths, modes ),
        [ & ]( u32 bits, bool padding )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( "strncpy" );
        const auto destination = f.global( 4 );
        const auto result_slot = f.global( ptr );
        const auto size = f.constant( padding ? 1 : 4, ptr );
        const auto bytes = f.constant( padding ? 0 : 0x6261, padding ? 1 : 2 );
        const auto count = f.constant( padding ? 4 : 2, ptr );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 2, size } );
        f.emit( main, 0, Opcode::STORE, "lc", { 2, bytes } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, destination } );
        f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 2, count } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        const auto base = *f.state().globals().statics[ destination ].numeral_u64();
        for ( u64 i = 0; i < 4; ++i )
        {
            const auto byte = f.storage( f.state() ).read( base + i );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.initialized.is_true(),
                .expected = padding || i < 2,
            } );
            if ( byte.initialized.is_true() )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = byte.value.numeral_u64(),
                    .expected = padding ? 0u : static_cast< u32 >( 'a' + i ),
                } );
            }
        }
    } );
}

SYMSALA_TEST( overlaps_are_atomic )
{
    constexpr std::array widths = { 32u, 64u };
    constexpr std::array modes = { false, true };
    constexpr std::array directions = { 0u, 1u, 2u };

    for_subtests( combinations( widths, modes, directions ),
        [ & ]( u32 bits, bool bounded, unsigned direction )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( bounded ? "strncpy" : "strcpy" );
        const auto buffer = f.global( 8 );
        const auto result_slot = f.global( ptr );
        const auto initial = f.constant( 0x0000000000636261ULL, 8 );
        const auto sentinel = f.constant( 123, ptr );
        const auto one = f.constant( 1, ptr );
        const auto four = f.constant( 4, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, buffer } );
        f.emit( main, 0, Opcode::COPY, "ll", { 2, 1 } );
        if ( direction != 0 )
        {
            f.emit( main, 0, Opcode::ADD, "llc",
                { direction == 1 ? 1u : 2u, direction == 1 ? 1u : 2u, one }, "u" );
        }
        if ( bounded )
            f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 2, four } );
        else
            f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 2 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::OverlappingCopy } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 123u,
        } );
        const auto base = *f.state().globals().statics[ buffer ].numeral_u64();
        for ( u64 i = 0; i < 8; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage( f.state() ).read( base + i ).value.numeral_u64(),
                .expected = ( 0x636261ULL >> ( 8 * i ) ) & 0xff,
            } );
        }
    } );
}

SYMSALA_TEST( source_fault_before_writes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( "strcpy" );
        const auto destination = f.global( 4 );
        const auto result_slot = f.global( ptr );
        const auto initial = f.constant( 0xcccccccc, 4 );
        const auto sentinel = f.constant( 123, ptr );
        const auto one = f.constant( 1, ptr );
        const auto a = f.constant( 'a', 1 );
        f.emit( main, 0, Opcode::COPY, "sc", { destination, initial } );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 2, one } );
        f.emit( main, 0, Opcode::STORE, "lc", { 2, a } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, destination } );
        f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 2 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 123u,
        } );
        const auto base = *f.state().globals().statics[ destination ].numeral_u64();
        for ( u64 i = 0; i < 4; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage( f.state() ).read( base + i ).value.numeral_u64(),
                .expected = 0xccu,
            } );
        }
    } );
}

SYMSALA_TEST( destination_fault_keeps_prefix )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( "strcpy" );
        const auto source = f.text( "abc" );
        const auto result_slot = f.global( ptr );
        const auto sentinel = f.constant( 123, ptr );
        const auto two = f.constant( 2, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 1, two } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, source } );
        f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 2 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
        const auto base = f.local_pointer( f.state(), 1 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( base ).value.numeral_u64(),
            .expected = static_cast< u64 >( 'a' ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( base + 1 ).value.numeral_u64(),
            .expected = static_cast< u64 >( 'b' ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 123u,
        } );
    } );
}

SYMSALA_TEST( symbolic_bound )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr } );
        const auto function = f.string_function( "strncpy" );
        const auto input = f.external( "__VERIFIER_nondet_size_t", { ptr } );
        const auto source = f.text( "a" );
        const auto destination = f.global( 3 );
        const auto result_slot = f.global( ptr );
        const auto initial = f.constant( 0xcccccc, 3 );
        const auto four = f.constant( 4, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { destination, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::REM, "llc", { 0, 0, four }, "u" );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, destination } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 3, source } );
        f.emit( main, 0, Opcode::CALL, "fllll", { function, 1, 2, 3, 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 4u,
        } );
        unsigned unchanged = 0;
        unsigned truncated = 0;
        unsigned terminated = 0;
        unsigned padded = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            SYMSALA_CHECK( !state.external );
            const auto base = *state.globals().statics[ destination ].numeral_u64();
            const auto first = *f.storage( state ).read( base ).value.numeral_u64();
            const auto second = *f.storage( state ).read( base + 1 ).value.numeral_u64();
            const auto third = *f.storage( state ).read( base + 2 ).value.numeral_u64();
            unchanged += first == 0xcc;
            truncated += first == 'a' && second == 0xcc;
            terminated += second == 0 && third == 0xcc;
            padded += third == 0;
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = unchanged + truncated + terminated + padded,
            .expected = 4u,
        } );
        SYMSALA_CHECK( unchanged && truncated && terminated && padded );
    } );
}

SYMSALA_TEST( symbolic_alias )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr } );
        const auto function = f.string_function( "strcpy" );
        const auto input = f.external( "__VERIFIER_nondet_size_t", { ptr } );
        const auto buffer = f.global( 4 );
        const auto result_slot = f.global( ptr );
        const auto initial = f.constant( 0xcccc0061, 4 );
        const auto two = f.constant( 2, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::REM, "llc", { 0, 0, two }, "u" );
        f.emit( main, 0, Opcode::MUL, "llc", { 0, 0, two }, "u" );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, buffer } );
        f.emit( main, 0, Opcode::ADD, "lll", { 3, 2, 0 }, "u" );
        f.emit( main, 0, Opcode::CALL, "flll", { function, 1, 3, 2 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        unsigned completed = 0;
        unsigned overlapping = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            const bool success = state.status() == exec::State::Status::Completed;
            completed += success;
            overlapping += state.status() == exec::State::Status::Error;
            const auto base = *state.globals().statics[ buffer ].numeral_u64();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage( state ).read( base + 2 ).value.numeral_u64(),
                .expected = success ? static_cast< u64 >( 'a' ) : 0xccu,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage( state ).read( base + 3 ).value.numeral_u64(),
                .expected = success ? 0u : 0xccu,
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = overlapping,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( bad_result_after_copy )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto function = f.string_function( "strcpy" );
        const auto source = f.text( "a" );
        const auto destination = f.global( 2 );
        const auto zero = f.constant( 0, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, destination } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, source } );
        f.emit( main, 0, Opcode::CALL, "fcll", { function, zero, 0, 1 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
        SYMSALA_CHECK( f.state().external.has_value() );
        const auto base = *f.state().globals().statics[ destination ].numeral_u64();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( base ).value.numeral_u64(),
            .expected = static_cast< u64 >( 'a' ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( base + 1 ).value.numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( address_wrap_before_writes )
{
    constexpr std::array widths = { 32u, 64u };
    constexpr std::array modes = { false, true };

    for_subtests( combinations( widths, modes ),
        [ & ]( u32 bits, bool source_wrap )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr, ptr } );
        const auto function = f.string_function( "strcpy" );
        const auto text = f.text( "a" );
        const auto destination = f.global( 2 );
        const auto result_slot = f.global( ptr );
        const auto max = f.constant( f.config.layout.max(), ptr );
        const auto zero = f.constant( 0, ptr );
        const auto x = f.constant( 'x', 1 );
        const auto sentinel = f.constant( 123, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, zero } );
        f.emit( main, 0, Opcode::SUB, "lcl", { 1, max, 0 }, "u" );
        f.emit( main, 0, Opcode::MALLOC, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::COPY, "lc", { 0, max } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, x } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 3, result_slot } );
        if ( source_wrap )
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 4, destination } );
        else
            f.emit( main, 0, Opcode::ADDRESS, "lc", { 4, text } );
        f.emit( main, 0, Opcode::CALL, "flll",
            { function, 3, source_wrap ? 4u : 0u, source_wrap ? 0u : 4u } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::OutOfBounds } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 123u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( f.config.layout.max() ).value.numeral_u64(),
            .expected = static_cast< u64 >( 'x' ),
        } );
    } );
}

SYMSALA_TEST( padding_overlap_and_adjacent_prefix )
{
    constexpr std::array widths = { 32u, 64u };
    constexpr std::array modes = { false, true };

    for_subtests( combinations( widths, modes ),
        [ & ]( u32 bits, bool padding )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( "strncpy" );
        const auto buffer = f.global( 8 );
        const auto result_slot = f.global( ptr );
        const u64 contents = padding ? 0x7878787800787878ULL : 0x62617878;
        const auto initial = f.constant( contents, 8 );
        const auto two = f.constant( 2, ptr );
        const auto count = f.constant( padding ? 4 : 2, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, buffer } );
        f.emit( main, 0, Opcode::ADD, "llc", { 2, 1, two }, "u" );
        f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 2, count } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        if ( padding )
            f.check_fault( { .expected = mem::FaultKind::OverlappingCopy } );
        else
            f.check_completed();
        const auto base = *f.state().globals().statics[ buffer ].numeral_u64();
        const auto expected = padding ? contents : 0x62616261;
        for ( u64 i = 0; i < 8; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage( f.state() ).read( base + i ).value.numeral_u64(),
                .expected = ( expected >> ( i * 8 ) ) & 0xff,
            } );
        }
    } );
}

SYMSALA_TEST( long_copy )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( "strncpy" );
        const auto source = f.text( std::string( 257, 'x' ) );
        const auto destination = f.global( 260 );
        const auto result_slot = f.global( ptr );
        const auto count = f.constant( 259, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, destination } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, source } );
        f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 2, count } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        const auto base = *f.state().globals().statics[ destination ].numeral_u64();
        for ( u64 i = 0; i < 260; ++i )
        {
            const auto byte = f.storage( f.state() ).read( base + i );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.initialized.is_true(),
                .expected = i < 259,
            } );
            if ( i < 259 )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = byte.value.numeral_u64(),
                    .expected = i < 257 ? static_cast< u64 >( 'x' ) : 0u,
                } );
            }
        }
    } );
}

SYMSALA_TEST( source_lifetime_and_initialization )
{
    constexpr std::array widths = { 32u, 64u };
    constexpr std::array modes = { false, true };

    for_subtests( combinations( widths, modes ),
        [ & ]( u32 bits, bool freed )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto function = f.string_function( "strcpy" );
        const auto result_slot = f.global( ptr );
        const auto destination = f.global( 2 );
        const auto two = f.constant( 2, ptr );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 2, two } );
        if ( freed )
            f.emit( main, 0, Opcode::FREE, "l", { 2 } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, destination } );
        f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 2 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = freed
            ? mem::FaultKind::UseAfterLifetime
            : mem::FaultKind::Uninitialized } );
        const auto base = *f.state().globals().statics[ destination ].numeral_u64();
        SYMSALA_CHECK( f.storage( f.state() ).read( base ).initialized.is_false() );
    } );
}

SYMSALA_TEST( symbolic_source_replay )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        f.generation();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, 1 } );
        const auto function = f.string_function( "strcpy" );
        const auto input = f.external( "__VERIFIER_nondet_uchar", { ptr } );
        const auto target = f.external( "reach_error" );
        const auto source = f.global( 2 );
        const auto destination = f.global( 3 );
        const auto result_slot = f.global( ptr );
        const auto zero = f.constant( 0, 2 );
        const auto a = f.constant( 'a', 1 );
        f.emit( main, 0, Opcode::COPY, "sc", { source, zero } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, source } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 2 } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, destination } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 2 } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 3, 1 } );
        const auto good = f.equal_branch( main, 0, 3, a );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = input_decimal( f.check_test().concrete.inputs[ 0 ] ),
            .expected = "97",
        } );
    } );
}

} // namespace sala::sym::test
