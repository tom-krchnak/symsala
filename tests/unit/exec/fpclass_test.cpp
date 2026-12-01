#include "fixture/fpclass.hpp"
#include "fixture/combinations.hpp"
#include "utils/string.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( ieee_classes_and_masks )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 bits, FloatFormat format )
    {
        FloatingClassFixture f( bits, format );
        const auto main = f.function( "main", { f.pointer_bytes() } );
        const auto callee = f.intrinsic();

        std::vector< FloatingClassFixture::Expected > expected;
        for ( const auto entry : f.classes() )
        {
            const std::array masks
            {
                0u, entry.flag, 0x3ffu ^ entry.flag, 0x3ffu, 3u, 504u
            };

            for ( const auto mask : masks )
            {
                expected.push_back( { f.literal_call( main, callee, entry.raw, mask ),
                    ( entry.flag & mask ) != 0 } );
            }
        }

        f.emit( main, 0, Opcode::RET );
        SYMSALA_CHECK( f.run() == exec::RunResult::Exhausted );
        f.check_stopped( { .expected = exec::State::Status::Completed } );

        for ( const auto &entry : expected )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_byte( entry.slot ),
                .expected = entry.value
            } );
            SYMSALA_CHECK( f.result_byte( entry.slot, 1 ) == 0x5a );
        }

        SYMSALA_CHECK( f.state().inputs.empty() );
    } );
}

SYMSALA_TEST( symbolic_payload_and_witness )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 bits, FloatFormat format )
    {
        FloatingClassFixture f( bits, format );
        f.generation();
        const auto main = f.function( "main",
            { format.width / 8, f.pointer_bytes(), 1 } );
        const auto input = f.external( format.width == 32
            ? "__VERIFIER_nondet_uint"
            : "__VERIFIER_nondet_ulonglong", { f.pointer_bytes() } );

        const auto callee = f.intrinsic();
        const auto target = f.external( "reach_error" );
        const auto mask = f.constant( 1, 4 );
        const auto one = f.constant( 1, 1 );
        const auto raw = format.sign() | format.infinity | 1;
        const auto payload = f.constant( raw, format.width / 8 );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 2 } );
        f.emit( main, 0, Opcode::CALL, "fllc", { callee, 1, 0, mask } );
        const auto classified = f.equal_branch( main, 0, 2, one );
        const auto good = f.equal_branch( main, classified, 0, payload );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        SYMSALA_CHECK( f.run() == exec::RunResult::Covered );

        const auto &generated = f.check_test().concrete.inputs;
        SYMSALA_CHECK( generated.size() == 1 );
        SYMSALA_CHECK( generated[ 0 ].width == format.width );
        SYMSALA_CHECK( generated[ 0 ].low == raw );
        SYMSALA_CHECK( f.covered_state().inputs.size() == 1 );
    } );
}

SYMSALA_TEST( signaling_float_input_keeps_replay_restriction )
{
    for ( const auto format : float_formats )
    {
        FloatingClassFixture f( 64, format );
        f.generation();
        const auto main = f.function( "main", { format.width / 8, 8, 1 } );
        const auto input = f.external( format.width == 32
            ? "__VERIFIER_nondet_float" : "__VERIFIER_nondet_double", { 8 } );

        const auto callee = f.intrinsic();
        const auto target = f.external( "reach_error" );
        const auto mask = f.constant( 1, 4 );
        const auto one = f.constant( 1, 1 );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 2 } );
        f.emit( main, 0, Opcode::CALL, "fllc", { callee, 1, 0, mask } );
        const auto good = f.equal_branch( main, 0, 2, one );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        SYMSALA_CHECK_THROWS_AS( exc::ExecError, f.run() );
        SYMSALA_CHECK( f.executor->analysis().coverage_hit().has_value() );
        const auto &generated = f.executor->analysis().generation();
        SYMSALA_CHECK( generated.failure.has_value() );
        SYMSALA_CHECK( generated.tests.empty() );
        SYMSALA_CHECK( util::contains( *generated.failure,
            "no TestCoCa-representable floating-point inputs" ) );
    }
}

SYMSALA_TEST( invalid_signatures_and_masks )
{
    const std::array kinds{ 0u, 1u, 2u, 3u, 4u };
    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, u32 kind )
    {
        FloatingClassFixture f( bits, float_formats[ 0 ] );
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4 } );

        const auto callee = kind == 0
            ? f.external( f.name(), { ptr, 4 } )
            : f.external( f.name(), { ptr, kind == 1 ? 8u : 4u,
                kind == 2 ? 8u : 4u } );
        const auto slot = f.global( 2 );
        const auto marker = f.constant( 0x5aa5, 2 );
        const auto raw = f.constant( 0, kind == 1 ? 8 : 4 );
        const auto mask = f.constant( kind == 3 ? 0x400 : 1, kind == 2 ? 8 : 4 );

        f.emit( main, 0, Opcode::COPY, "sc", { slot, marker } );
        if ( kind == 4 )
        {
            const auto input = f.external( "__VERIFIER_nondet_uint", { ptr } );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 1 } );
            f.emit( main, 0, Opcode::CALL, "fl", { input, 0 } );
        }

        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, slot } );
        if ( kind == 0 )
            f.emit( main, 0, Opcode::CALL, "flc", { callee, 0, raw } );
        else if ( kind == 4 )
            f.emit( main, 0, Opcode::CALL, "flcl", { callee, 0, raw, 1 } );
        else
            f.emit( main, 0, Opcode::CALL, "flcc", { callee, 0, raw, mask } );

        f.emit( main, 0, Opcode::RET );

        SYMSALA_CHECK( f.run() == exec::RunResult::Incomplete );
        f.check_incomplete();
        SYMSALA_CHECK( f.result_byte( slot ) == 0xa5 );
        SYMSALA_CHECK( f.result_byte( slot, 1 ) == 0x5a );
    } );
}

SYMSALA_TEST( invalid_return_buffer )
{
    for_subtests( combinations( pointer_widths, float_formats ),
        [ & ]( u32 bits, FloatFormat format )
    {
        FloatingClassFixture f( bits, format );
        const auto main = f.function( "main" );
        const auto callee = f.intrinsic();
        const auto null = f.constant( 0, f.pointer_bytes() );
        const auto raw = f.constant( format.one, format.width / 8 );
        const auto mask = f.constant( 256, 4 );

        f.emit( main, 0, Opcode::CALL, "fccc", { callee, null, raw, mask } );
        f.emit( main, 0, Opcode::RET );
        SYMSALA_CHECK( f.run() == exec::RunResult::Exhausted );

        f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
        SYMSALA_CHECK( f.state().frame().loc.instr == 0 );
    } );
}

} // namespace sala::sym::test
