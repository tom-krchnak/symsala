#include "fixture/output.hpp"
#include "fixture/combinations.hpp"
#include "utils/string.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( printf_counts )
{
    const std::array values{ 0u, 9u, 10u, 0x7fffffffu, 0x80000000u };
    const std::array counts{ 1u, 1u, 2u, 10u, 11u };

    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( u32 i = 0; i < values.size(); ++i )
        {
            OutputFixture f( bits );
            const auto call = f.prepare( "printf", "%d" );
            const auto value = f.constant( values[ i ], 4 );

            f.emit( call.main, 0, Opcode::CALL, "fllc",
                { call.callee, 0, 1, value } );
            f.emit( call.main, 0, Opcode::RET );

            SYMSALA_CHECK( f.run() == exec::RunResult::Exhausted );
            SYMSALA_CHECK( f.result_bits( f.state(), call.slot ) == counts[ i ] );
        }

        OutputFixture f( bits );
        const auto call = f.prepare( "printf", "a%% %d %i %s" );
        const auto minimum = f.constant( 0x80000000, 4 );
        const auto negative = f.constant( 0xfffffff9, 4 );
        const auto text = f.text( "xy" );

        f.emit( call.main, 0, Opcode::ADDRESS, "lc", { 2, text } );
        f.emit( call.main, 0, Opcode::CALL, "fllccl",
            { call.callee, 0, 1, minimum, negative, 2 } );
        f.emit( call.main, 0, Opcode::RET );

        SYMSALA_CHECK( f.run() == exec::RunResult::Exhausted );
        SYMSALA_CHECK( f.result_bits( f.state(), call.slot ) == 20 );
    } );
}

SYMSALA_TEST( puts_unobserved_or_sign_checked_return_replays )
{
    const std::array checked{ false, true };
    for_subtests( combinations( pointer_widths, checked ),
        [ & ]( u32 bits, bool check_sign )
    {
        OutputFixture f( bits );
        f.generation();
        const auto call = f.prepare( "puts", "hello" );
        f.emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );

        u32 next = 0;
        if ( check_sign )
        {
            const auto zero = f.constant( 0, 4 );
            const auto one = f.constant( 1, 1 );
            f.emit( call.main, 0, Opcode::GREATER_EQUAL, "lsc",
                { 4, call.slot, zero }, "s" );
            next = f.equal_branch( call.main, 0, 4, one );
        }

        f.target_after_input( call.main, next );
        SYMSALA_CHECK( f.run() == exec::RunResult::Covered );

        const auto &test = f.check_test().concrete.inputs;
        SYMSALA_CHECK( test.size() == 1 );
        SYMSALA_CHECK( test[ 0 ].type == InputType::UInt );
        SYMSALA_CHECK( test[ 0 ].low == 17 );
        SYMSALA_CHECK( f.covered_state().inputs[ 0 ].is_opaque_result() );
    } );
}

SYMSALA_TEST( puts_exact_return_is_not_a_fake_input )
{
    OutputFixture f( 64 );
    f.generation();
    const auto call = f.prepare( "puts", "hello" );
    const auto value = f.constant( 42, 4 );
    const auto target = f.external( "reach_error" );

    f.emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );
    f.emit( call.main, 0, Opcode::COPY, "ls", { 3, call.slot } );
    const auto good = f.equal_branch( call.main, 0, 3, value );
    f.emit( call.main, good, Opcode::CALL, "f", { target } );

    SYMSALA_CHECK_THROWS_AS( exc::ExecError, f.run() );

    const auto &generated = f.executor->analysis().generation();
    SYMSALA_CHECK( generated.tests.empty() );
    SYMSALA_CHECK( generated.failure.has_value() );
    SYMSALA_CHECK( util::contains( *generated.failure, "puts return value" ) );
}

SYMSALA_TEST( unsupported_printf_keeps_destination )
{
    const std::array formats{ "%f", "%n", "%02d", "%", "%s", "%d" };
    for_subtests( combinations( pointer_widths, formats ),
        [ & ]( u32 bits, const char *format )
    {
        OutputFixture f( bits );
        const auto call = f.prepare( "printf", format );

        if ( std::string_view( format ) == "%d" )
        {
            const auto wrong = f.constant( 1, 8 );
            f.emit( call.main, 0, Opcode::CALL, "fllc",
                { call.callee, 0, 1, wrong } );
        }
        else
            f.emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );

        f.emit( call.main, 0, Opcode::RET );
        SYMSALA_CHECK( f.run() == exec::RunResult::Incomplete );
        f.check_incomplete();
        SYMSALA_CHECK( f.result_bits( f.state(), call.slot ) == 0x12345678 );
    } );
}

SYMSALA_TEST( output_string_and_result_faults )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        OutputFixture f( bits );
        const auto call = f.prepare( "printf", "%s" );
        const auto null = f.constant( 0, f.pointer_bytes() );

        f.emit( call.main, 0, Opcode::CALL, "fllc", { call.callee, 0, 1, null } );
        f.emit( call.main, 0, Opcode::RET );
        SYMSALA_CHECK( f.run() == exec::RunResult::Exhausted );
        f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
        SYMSALA_CHECK( f.result_bits( f.state(), call.slot ) == 0x12345678 );

        OutputFixture g( bits );
        const auto empty = g.prepare( "printf", "" );
        const auto bad = g.constant( 0, g.pointer_bytes() );

        g.emit( empty.main, 0, Opcode::CALL, "fcl", { empty.callee, bad, 1 } );
        g.emit( empty.main, 0, Opcode::RET );
        SYMSALA_CHECK( g.run() == exec::RunResult::Exhausted );
        g.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
    } );
}

SYMSALA_TEST( unused_printf_arguments_do_not_change_scanned_counts )
{
    const std::array string_modes = { false, true };
    const std::array lengths = { 0u, 65u, 257u };
    const std::array unused_counts = { 0u, 64u };

    for_subtests( combinations( pointer_widths, string_modes, lengths, unused_counts ),
        [ & ]( const u32 bits, const bool string, const u32 length, const u32 unused )
    {
        OutputFixture f( bits );
        const std::string text( length, 'a' );
        const auto call = f.prepare( "printf", string ? "%s" : text );
        Instr *instruction;
        if ( string )
        {
            const auto source = f.text( text );
            f.emit( call.main, 0, Opcode::ADDRESS, "lc", { 2, source } );
            instruction = &f.emit( call.main, 0, Opcode::CALL, "flll",
                { call.callee, 0, 1, 2 } );
        }
        else
            instruction = &f.emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );

        f.unused_arguments( *instruction, unused );
        f.emit( call.main, 0, Opcode::RET );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        f.check_completed();
        SYMSALA_CHECK( !f.state().external.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.result_bits( f.state(), call.slot ),
            .expected = length
        } );
    } );
}

SYMSALA_TEST( printf_scan_forks_keep_independent_cursors_and_arguments )
{
    const std::array string_modes = { false, true };
    const std::array unused_counts = { 0u, 64u };
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS };

    for_subtests( combinations( pointer_widths, string_modes, unused_counts, strategies ),
        [ & ]( const u32 bits, const bool string, const u32 unused,
            const search::Strategy strategy )
    {
        OutputFixture f( bits );
        f.config.search.strategy = strategy;
        const auto call = f.forked_byte( string, unused );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u
        } );

        u32 short_count = 0, long_count = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed
            } );
            SYMSALA_CHECK( !state.external.has_value() );
            const auto count = f.result_bits( state, call.slot );
            short_count += count == ( string ? 3u : 0u );
            long_count += count == ( string ? 4u : 1u );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = short_count,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = long_count,
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( printf_completion_forks_can_reset_one_continuation )
{
    const std::array string_modes = { false, true };
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS };

    for_subtests( combinations( pointer_widths, string_modes, strategies ),
        [ & ]( const u32 bits, const bool string, const search::Strategy strategy )
    {
        OutputFixture f( bits );
        f.config.search.strategy = strategy;
        const auto call = f.forked_destination( string, 64 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u
        } );

        u32 completed = 0, faulted = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            if ( state.status() == exec::State::Status::Completed )
            {
                ++completed;
                SYMSALA_CHECK( !state.external.has_value() );
                SYMSALA_CHECK( !state.terminal.has_value() );
            }
            else
            {
                ++faulted;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Error
                } );
                SYMSALA_CHECK( state.external.has_value() );
                SYMSALA_CHECK( state.terminal.has_value() );
                SYMSALA_CHECK( state.terminal->error.is_fault() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->error.fault().kind,
                    .expected = mem::FaultKind::InvalidAccess
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.result_bits( state, call.slot ),
                    .expected = 0x12345678u
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = faulted,
            .expected = 1u
        } );
    } );
}

} // namespace sala::sym::test
