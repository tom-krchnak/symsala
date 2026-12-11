#include "fixture/nondet_memory.hpp"
#include "fixture/combinations.hpp"
#include "utils/string.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( exact_range )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto memory = f.memory_function();
        const auto buffer = f.global( 4 );
        const auto initial = f.constant( 0x44332211, 4 );
        const auto one = f.constant( 1, ptr );
        const auto two = f.constant( 2, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, buffer } );
        f.emit( main, 0, Opcode::ADD, "llc", { 0, 0, one }, "u" );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, two } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        const auto address = *f.state().globals().statics[ buffer ].numeral_u64();
        const auto &storage = f.storage( f.state() );
        SYMSALA_CHECK_EQUAL( {
            .actual = storage.read( address ).value.numeral_u64(),
            .expected = 0x11u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = storage.read( address + 3 ).value.numeral_u64(),
            .expected = 0x44u,
        } );
        const auto first = storage.read( address + 1 );
        const auto second = storage.read( address + 2 );
        SYMSALA_CHECK( first.initialized.is_true() && second.initialized.is_true() );
        SYMSALA_CHECK( !first.value.is_numeral() && !second.value.is_numeral() );
        SYMSALA_CHECK( !first.value.identical( second.value ) );
        SYMSALA_CHECK( first.value.identical( storage.read( address + 1 ).value ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().inputs.size(),
            .expected = 1u,
        } );
        f.check_effect( f.state().inputs[ 0 ] );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().inputs[ 0 ].location.instr,
            .expected = 3u,
        } );
    } );
}

SYMSALA_TEST( independent_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        f.cover_error_call();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 1, 1 } );
        const auto memory = f.memory_function();
        const auto target = f.external( "reach_error" );
        const auto buffer = f.global( 2 );
        const auto one = f.constant( 1, ptr );
        const auto two = f.constant( 2, ptr );
        const auto seven = f.constant( 7, 1 );
        const auto nine = f.constant( 9, 1 );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, buffer } );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, two } );
        f.emit( main, 0, Opcode::ADD, "llc", { 1, 0, one }, "u" );
        f.emit( main, 0, Opcode::LOAD, "ll", { 2, 0 } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 3, 1 } );
        auto good = f.equal_branch( main, 0, 2, seven );
        good = f.equal_branch( main, good, 3, nine );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        f.check_effect( f.covered_state().inputs[ 0 ] );
    } );
}

SYMSALA_TEST( fresh_calls )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        f.cover_error_call();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 1, 1 } );
        const auto memory = f.memory_function();
        const auto target = f.external( "reach_error" );
        const auto buffer = f.global( 1 );
        const auto one = f.constant( 1, ptr );
        const auto seven = f.constant( 7, 1 );
        const auto nine = f.constant( 9, 1 );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, buffer } );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, one } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, one } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 2, 0 } );
        auto good = f.equal_branch( main, 0, 1, seven );
        good = f.equal_branch( main, good, 2, nine );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        const auto &events = f.covered_state().inputs;
        SYMSALA_CHECK_EQUAL( {
            .actual = events.size(),
            .expected = 2u,
        } );
        f.check_effect( events[ 0 ] );
        f.check_effect( events[ 1 ] );
    } );
}

SYMSALA_TEST( zero_length )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        const auto main = f.function( "main" );
        const auto memory = f.memory_function();
        const auto buffer = f.global( 4 );
        const auto initial = f.constant( 0x44332211, 4 );
        const auto zero = f.constant( 0, f.pointer_bytes() );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::CALL, "fcc", { memory, zero, zero } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        const auto address = *f.state().globals().statics[ buffer ].numeral_u64();
        for ( u64 i = 0; i < 4; ++i )
        {
            const auto byte = f.storage( f.state() ).read( address + i );
            SYMSALA_CHECK( byte.initialized.is_true() );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.value.numeral_u64(),
                .expected = ( 0x44332211u >> ( 8 * i ) ) & 0xffu,
            } );
        }
        f.check_effect( f.state().inputs[ 0 ] );
    } );
}

SYMSALA_TEST( fault_snapshots )
{
    const std::array kind_cases =
        {
            mem::FaultKind::InvalidAccess,
            mem::FaultKind::OutOfBounds,
            mem::FaultKind::UseAfterLifetime,
        };

    for_subtests( combinations( pointer_widths, kind_cases ),
        [ & ]( u32 bits, const auto kind )
    {
        NondetMemoryFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto memory = f.memory_function();
        const auto buffer = f.global( 4 );
        const auto initial = f.constant( 0x44332211, 4 );
        const auto zero = f.constant( 0, ptr );
        const auto four = f.constant( 4, ptr );
        const auto size = f.constant( kind == mem::FaultKind::OutOfBounds
            ? 5 : 4, ptr );

        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        if ( kind == mem::FaultKind::InvalidAccess )
            f.emit( main, 0, Opcode::COPY, "lc", { 0, zero } );
        else if ( kind == mem::FaultKind::UseAfterLifetime )
        {
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, four } );
            f.emit( main, 0, Opcode::STORE, "lc", { 0, initial } );
            f.emit( main, 0, Opcode::FREE, "l", { 0 } );
        }
        else
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, buffer } );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, size } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = kind } );
        SYMSALA_CHECK( f.state().inputs.empty() );

        const auto address = *f.state().globals().statics[ buffer ].numeral_u64();
        for ( u64 i = 0; i < 4; ++i )
        {
            const auto byte = f.storage( f.state() ).read( address + i );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.value.numeral_u64(),
                .expected = ( 0x44332211u >> ( 8 * i ) ) & 0xffu,
            } );
        }
    } );
}

SYMSALA_TEST( partial_outcomes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 1, ptr, ptr } );
        const auto memory = f.memory_function();
        const auto boolean = f.external( "__VERIFIER_nondet_bool", { ptr } );
        const auto buffer = f.global( 4 );
        const auto initial = f.constant( 0x44332211, 4 );
        const auto four = f.constant( 4, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, buffer } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 3, 1 } );
        f.emit( main, 0, Opcode::CALL, "fl", { boolean, 3 } );
        f.emit( main, 0, Opcode::EXTEND, "ll", { 2, 1 }, "u" );
        f.emit( main, 0, Opcode::MUL, "lll", { 0, 0, 2 }, "u" );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, four } );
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
        unsigned success = 0;
        unsigned faults = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            const auto address = *state.globals().statics[ buffer ].numeral_u64();
            if ( state.status() == exec::State::Status::Completed )
            {
                ++success;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs.size(),
                    .expected = 2u,
                } );
                f.check_effect( state.inputs[ 1 ] );
            }
            else
            {
                ++faults;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Error,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->error.fault().kind,
                    .expected = mem::FaultKind::InvalidAccess,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().loc.instr,
                    .expected = 6u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.storage( state ).read( address ).value.numeral_u64(),
                    .expected = 0x11u,
                } );
            }
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = success,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = faults,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( symbolic_length )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        f.generation();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr, 1, 1 } );
        const auto memory = f.memory_function();
        const auto length = f.external( "__VERIFIER_nondet_size_t", { ptr } );
        const auto target = f.external( "reach_error" );
        const auto buffer = f.global( 4 );
        const auto initial = f.constant( 0x44332211, 4 );
        const auto one = f.constant( 1, ptr );
        const auto two = f.constant( 2, ptr );
        const auto seven = f.constant( 7, 1 );
        const auto nine = f.constant( 9, 1 );

        f.emit( main, 0, Opcode::COPY, "sc", { buffer, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { length, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, buffer } );
        f.emit( main, 0, Opcode::ADD, "llc", { 2, 2, one }, "u" );
        auto good = f.equal_branch( main, 0, 0, two );
        f.emit( main, good, Opcode::CALL, "fll", { memory, 2, 0 } );
        f.emit( main, good, Opcode::ADD, "llc", { 3, 2, one }, "u" );
        f.emit( main, good, Opcode::LOAD, "ll", { 4, 2 } );
        f.emit( main, good, Opcode::LOAD, "ll", { 5, 3 } );
        good = f.equal_branch( main, good, 4, seven );
        good = f.equal_branch( main, good, 5, nine );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        const auto &state = f.covered_state();
        SYMSALA_CHECK( f.storage( state ).is_array() );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.inputs.size(),
            .expected = 2u,
        } );
        f.check_effect( state.inputs[ 1 ] );
        const auto &inputs = f.check_test().concrete.inputs;
        SYMSALA_CHECK_EQUAL( {
            .actual = inputs.size(),
            .expected = 3u,
        } );
        const std::array expected{ 2u, 7u, 9u };
        for ( size_t i = 0; i < inputs.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = inputs[ i ].type,
                .expected = i == 0 ? InputType::SizeT : InputType::UChar,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = inputs[ i ].low,
                .expected = expected[ i ],
            } );
        }
    } );
}

SYMSALA_TEST( bulk_budget )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        f.generation();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto memory = f.memory_function();
        const auto length = f.external( "__VERIFIER_nondet_size_t", { ptr } );
        const auto target = f.external( "reach_error" );
        const auto buffer = f.global( 1U << 20 );
        const auto extent = f.constant( 1U << 20, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { length, 1 } );
        const auto good = f.equal_branch( main, 0, 0, extent );
        f.emit( main, good, Opcode::ADDRESS, "ls", { 2, buffer } );
        f.emit( main, good, Opcode::CALL, "fll", { memory, 2, 0 } );
        f.emit( main, good, Opcode::CALL, "fll", { memory, 2, 0 } );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        SYMSALA_CHECK_THROWS_AS( exc::ExecError,
            f.run() );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->analysis().result(),
            .expected = exec::RunResult::Covered,
        } );
        const auto &generated = f.executor->analysis().generation();
        SYMSALA_CHECK( generated.tests.empty() );
        SYMSALA_CHECK( generated.failure && util::contains( *generated.failure, "byte limit" ) );
        SYMSALA_CHECK( !std::filesystem::exists(
            f.executor->output()->directory() / "tests/test0001.xml" ) );
    } );
}

SYMSALA_TEST( uninitialized_arguments )
{
    const std::array pointer_cases = { false, true };

    for_subtests( combinations( pointer_widths, pointer_cases ),
        [ & ]( u32 bits, const bool pointer )
    {
        NondetMemoryFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto memory = f.memory_function();
        const auto zero = f.constant( 0, ptr );
        f.emit( main, 0, Opcode::COPY, "lc", { pointer ? 1u : 0u, zero } );
        f.emit( main, 0, Opcode::CALL, "fll", { memory, 0, 1 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::Uninitialized } );
        SYMSALA_CHECK( f.state().inputs.empty() );
    } );
}

SYMSALA_TEST( mixed_replay )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetMemoryFixture f( bits );

        f.generation();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { 4, ptr, ptr } );
        const auto memory = f.memory_function();
        const auto integer = f.external( "__VERIFIER_nondet_int", { ptr } );
        const auto target = f.external( "reach_error" );
        const auto buffer = f.global( 2 );
        const auto two = f.constant( 2, ptr );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 2, buffer } );
        f.emit( main, 0, Opcode::CALL, "fl", { integer, 1 } );
        f.emit( main, 0, Opcode::CALL, "flc", { memory, 2, two } );
        f.emit( main, 0, Opcode::CALL, "fl", { integer, 1 } );
        f.emit( main, 0, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        const auto &events = f.covered_state().inputs;
        SYMSALA_CHECK_EQUAL( {
            .actual = events.size(),
            .expected = 3u,
        } );
        SYMSALA_CHECK( events[ 0 ].unsupported.empty() );
        f.check_effect( events[ 1 ] );
        SYMSALA_CHECK( events[ 2 ].unsupported.empty() );
        const auto &inputs = f.check_test().concrete.inputs;
        const std::array expected{ InputType::Int, InputType::UChar,
            InputType::UChar, InputType::Int };
        SYMSALA_CHECK_EQUAL( {
            .actual = inputs.size(),
            .expected = expected.size(),
        } );
        for ( size_t i = 0; i < inputs.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = inputs[ i ].type,
                .expected = expected[ i ],
            } );
        }
    } );
}

SYMSALA_TEST( invalid_signatures )
{
    const std::array kind_cases = { 0u, 1u, 2u, 3u, 4u, 5u };

    for_subtests( combinations( pointer_widths, kind_cases ),
        [ & ]( u32 bits, unsigned kind )
    {
        NondetMemoryFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto memory = kind == 0
            ? f.external( "__VERIFIER_nondet_memory", { ptr } )
            : f.external( "__VERIFIER_nondet_memory", {
                kind == 5 ? ptr - 1 : ptr, kind == 1 ? ptr - 1 : ptr } );
        const auto zero = f.constant( 0, ptr );
        const auto byte = f.constant( 0, 1 );

        f.emit( main, 0, Opcode::COPY, "lc", { 0, zero } );
        if ( kind == 2 )
            f.emit( main, 0, Opcode::CALL, "fl", { memory, 0 } );
        else if ( kind == 3 )
            f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, byte } );
        else if ( kind == 4 )
            f.emit( main, 0, Opcode::CALL, "fcc", { memory, byte, zero } );
        else
            f.emit( main, 0, Opcode::CALL, "flc", { memory, 0, zero } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete();
        SYMSALA_CHECK( f.state().inputs.empty() );
    } );
}

SYMSALA_TEST( dispatch_priority )
{
    const std::array target_call_cases = { false, true };

    for_subtests( combinations( pointer_widths, target_call_cases ),
        [ & ]( u32 bits, const bool target_call )
    {
        NondetMemoryFixture f( bits );

        f.generation( target_call ? "__VERIFIER_nondet_memory" : "reach_error" );
        const auto main = f.function( "main" );
        const auto memory = f.function( "__VERIFIER_nondet_memory" );
        f.program.function_ref( memory ).set_external( target_call );
        const auto target = f.external( "reach_error" );

        f.emit( main, 0, Opcode::CALL, "f", { memory } );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( memory, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        SYMSALA_CHECK( f.covered_state().inputs.empty() );
        SYMSALA_CHECK( f.check_test().concrete.inputs.empty() );
    } );
}

} // namespace sala::sym::test
