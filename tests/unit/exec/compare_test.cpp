#include "fixture/compare.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( unsigned_first_difference )
{
    struct Case
    {
        u64 left;
        u64 right;
        u32 bytes;
        u32 result;
    };
    const Case cases[] = {
        { 0x0180, 0xff7f, 2, 1 },
        { 0xff7f, 0x0180, 2, 0xffffffffu },
        { 0x0180, 0x0180, 2, 0 },
        { 0x0300, 0x0100, 2, 2 },
        { 0, 255, 1, 0xffffff01u },
        { 255, 0, 1, 255 },
    };

    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto &entry : cases )
        {
            subtest( std::to_string( entry.left ) + ":"
                + std::to_string( entry.right ), [ & ]
            {
                CompareFixture f( bits );

                const auto ptr = f.pointer_bytes();
                const auto main = f.function( "main", { ptr, ptr, ptr } );
                const auto memcmp = f.comparison_function();
                const auto left = f.global( entry.bytes );
                const auto right = f.global( entry.bytes );
                const auto result_slot = f.global( 4 );
                const auto a = f.constant( entry.left, entry.bytes );
                const auto b = f.constant( entry.right, entry.bytes );
                const auto size = f.constant( entry.bytes, ptr );
                f.emit( main, 0, Opcode::COPY, "sc", { left, a } );
                f.emit( main, 0, Opcode::COPY, "sc", { right, b } );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, left } );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, right } );
                f.emit( main, 0, Opcode::CALL, "flllc", { memcmp, 0, 1, 2, size } );
                f.emit( main, 0, Opcode::RET );

                for ( unsigned run = 0; run < 2; ++run )
                {
                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Exhausted,
                    } );
                    f.check_completed();
                    SYMSALA_CHECK( !f.state().comparison );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.result_bits( f.state(), result_slot ),
                        .expected = entry.result,
                    } );
                }
            } );
        }
    } );
}

SYMSALA_TEST( zero_length )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        CompareFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto memcmp = f.comparison_function();
        const auto result_slot = f.global( 4 );
        const auto marker_slot = f.global( 1 );
        const auto zero = f.constant( 0, ptr );
        const auto one = f.constant( 1, 1 );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::CALL, "flccc", { memcmp, 0, zero, zero, zero } );
        f.emit( main, 0, Opcode::COPY, "sc", { marker_slot, one } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.result_bits( f.state(), result_slot ),
            .expected = 0u,
        } );
        const auto address = *f.state().statics[ marker_slot ].numeral_u64();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( address ).value.numeral_u64(),
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( validates_after_difference )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool left_missing : { false, true } )
        {
            CompareFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr, ptr, ptr } );
            const auto memcmp = f.comparison_function();
            const auto other = f.global( 2 );
            const auto result_slot = f.global( 4 );
            const auto two = f.constant( 2, ptr );
            const auto byte = f.constant( 41, 1 );
            const auto initialized = f.constant( 0x1122, 2 );
            const auto sentinel = f.constant( 0x12345678, 4 );
            f.emit( main, 0, Opcode::COPY, "sc", { other, initialized } );
            f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 1, two } );
            f.emit( main, 0, Opcode::STORE, "lc", { 1, byte } );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, other } );
            f.emit( main, 0, Opcode::CALL, "flllc", { memcmp, 0,
                left_missing ? 1u : 2u, left_missing ? 2u : 1u, two } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_fault( { .expected = mem::FaultKind::Uninitialized } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_bits( f.state(), result_slot ),
                .expected = 0x12345678u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state().frame().loc.instr,
                .expected = 6u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state().comparison->offset,
                .expected = 1u,
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_length )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        CompareFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr } );
        const auto memcmp = f.comparison_function();
        const auto input = f.external( "__VERIFIER_nondet_size_t", { ptr } );
        const auto left = f.global( 2 );
        const auto right = f.global( 2 );
        const auto result_slot = f.global( 4 );
        const auto a = f.constant( 0x0201, 2 );
        const auto b = f.constant( 0x0301, 2 );
        const auto three = f.constant( 3, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { left, a } );
        f.emit( main, 0, Opcode::COPY, "sc", { right, b } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::REM, "llc", { 0, 0, three }, "u" );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, left } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 3, right } );
        f.emit( main, 0, Opcode::CALL, "fllll", { memcmp, 1, 2, 3, 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 3u,
        } );
        unsigned equal = 0;
        unsigned less = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            SYMSALA_CHECK( !state.comparison );
            const auto value = f.result_bits( state, result_slot );
            equal += value == 0;
            less += value == 0xffffffffu;
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = equal,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = less,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( symbolic_bytes_and_replay )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        CompareFixture f( bits );

        f.generation();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { 2, ptr, ptr, ptr, 4 } );
        const auto input = f.external( "__VERIFIER_nondet_ushort", { ptr } );
        const auto memcmp = f.comparison_function();
        const auto target = f.external( "reach_error" );
        const auto right = f.global( 2 );
        const auto value = f.constant( 0x5678, 2 );
        const auto expected = f.constant( 0x1234, 2 );
        const auto difference = f.constant( 0xffffffbcu, 4 );
        const auto two = f.constant( 2, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { right, value } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, right } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 3, 4 } );
        f.emit( main, 0, Opcode::CALL, "flllc", { memcmp, 3, 1, 2, two } );
        auto good = f.equal_branch( main, 0, 0, expected );
        good = f.equal_branch( main, good, 4, difference );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        SYMSALA_CHECK( !f.covered_state().comparison );
        const auto &test = f.check_test();
        SYMSALA_CHECK_EQUAL( {
            .actual = input_decimal( test.concrete.inputs[ 0 ] ),
            .expected = "4660",
        } );
    } );
}

SYMSALA_TEST( invalid_return_buffer )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        CompareFixture f( bits );

        const auto main = f.function( "main" );
        const auto memcmp = f.comparison_function();
        const auto zero = f.constant( 0, f.pointer_bytes() );
        f.emit( main, 0, Opcode::CALL, "fcccc", { memcmp, zero, zero, zero, zero } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( invalid_sources )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool retired : { false, true } )
        {
            CompareFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr, ptr } );
            const auto memcmp = f.comparison_function();
            const auto result_slot = f.global( 4 );
            const auto zero = f.constant( 0, ptr );
            const auto one = f.constant( 1, ptr );
            const auto sentinel = f.constant( 0x12345678, 4 );
            f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            if ( retired )
            {
                f.emit( main, 0, Opcode::MALLOC, "lc", { 1, one } );
                f.emit( main, 0, Opcode::FREE, "l", { 1 } );
            }
            else
                f.emit( main, 0, Opcode::COPY, "lc", { 1, zero } );
            f.emit( main, 0, Opcode::CALL, "flllc", { memcmp, 0, 1, 1, one } );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_fault( { .expected = retired
                ? mem::FaultKind::UseAfterLifetime
                : mem::FaultKind::InvalidAccess } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_bits( f.state(), result_slot ),
                .expected = 0x12345678u,
            } );
        }
    } );
}

SYMSALA_TEST( address_wraparound )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        CompareFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr, ptr } );
        const auto memcmp = f.comparison_function();
        const auto result_slot = f.global( 4 );
        const auto zero = f.constant( 0, ptr );
        const auto max = f.constant( f.config.layout.max(), ptr );
        const auto two = f.constant( 2, ptr );
        const auto byte = f.constant( 41, 1 );
        const auto sentinel = f.constant( 0x12345678, 4 );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 4, result_slot } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, zero } );
        f.emit( main, 0, Opcode::SUB, "lcl", { 1, max, 0 }, "u" );
        f.emit( main, 0, Opcode::MALLOC, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::COPY, "lc", { 3, max } );
        f.emit( main, 0, Opcode::STORE, "lc", { 3, byte } );
        f.emit( main, 0, Opcode::CALL, "flllc", { memcmp, 4, 3, 3, two } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::OutOfBounds } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().comparison->offset,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.result_bits( f.state(), result_slot ),
            .expected = 0x12345678u,
        } );
    } );
}

SYMSALA_TEST( aliased_result_waits_for_validation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        CompareFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto memcmp = f.comparison_function();
        const auto other = f.global( 4 );
        const auto four = f.constant( 4, ptr );
        const auto byte = f.constant( 41, 1 );
        const auto initialized = f.constant( 0x11223344, 4 );
        f.emit( main, 0, Opcode::COPY, "sc", { other, initialized } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, four } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, byte } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, other } );
        f.emit( main, 0, Opcode::CALL, "flllc", { memcmp, 0, 0, 1, four } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::Uninitialized } );
        const auto pointer = f.local_pointer( f.state(), 0 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.state() ).read( pointer ).value.numeral_u64(),
            .expected = 41u,
        } );
        SYMSALA_CHECK( f.storage( f.state() ).read( pointer + 1 ).initialized.is_false() );
    } );
}

SYMSALA_TEST( invalid_signatures )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( unsigned kind = 0; kind < 4; ++kind )
        {
            subtest( std::to_string( kind ), [ & ]
            {
                CompareFixture f( bits );

                const auto ptr = f.pointer_bytes();
                const auto main = f.function( "main", { ptr } );
                const auto memcmp = kind == 0
                    ? f.external( "memcmp", { ptr, ptr, ptr } )
                    : f.external( "memcmp", { ptr, ptr, ptr, kind == 1 ? ptr - 1 : ptr } );
                const auto result_slot = f.global( 4 );
                const auto sentinel = f.constant( 0x12345678, 4 );
                const auto zero = f.constant( 0, ptr );
                const auto byte = f.constant( 0, 1 );
                f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                if ( kind == 2 )
                    f.emit( main, 0, Opcode::CALL, "flcc", { memcmp, 0, zero, zero } );
                else if ( kind == 3 )
                    f.emit( main, 0, Opcode::CALL, "flccc", { memcmp, 0, zero, zero, byte } );
                else
                    f.emit( main, 0, Opcode::CALL, "flccc", { memcmp, 0, zero, zero, zero } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Incomplete,
                } );
                f.check_incomplete();
                SYMSALA_CHECK( !f.state().comparison );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.result_bits( f.state(), result_slot ),
                    .expected = 0x12345678u,
                } );
            } );
        }
    } );
}

} // namespace sala::sym::test
