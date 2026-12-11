#include "exec/fixture/constant_initialization.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( constant_initialization_preserves_bytes_and_object_boundaries )
{
    const std::array sizes = { 0u, 1u, 255u, 256u, 257u, 65537u };
    const std::array< u8, 3 > suffix = { 0, 0xff, 0x5a };

    for_subtests( combinations( pointer_widths, sizes ),
        [ & ]( const u32 bits, const u32 size )
    {
        ConstantInitializationFixture f( bits );
        const auto bytes = f.pattern( size );
        const auto first = f.bytes_constant( bytes );
        const auto empty = f.bytes_constant( {} );
        const auto last = f.bytes_constant( suffix );
        f.empty_main();

        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        f.check_completed();
        f.check_constant( first, bytes );
        f.check_constant( empty, {} );
        f.check_constant( last, suffix );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().globals().constants.size(),
            .expected = 3u
        } );
    } );
}

SYMSALA_TEST( constant_initialization_does_not_detach_memory_for_every_byte )
{
    const std::array sizes = { 4096u, 65536u };

    for_subtests( combinations( pointer_widths, sizes ),
        [ & ]( const u32 bits, const u32 size )
    {
        ConstantInitializationFixture f( bits );
        const auto bytes = f.pattern( size );
        f.bytes_constant( bytes );
        f.empty_main();
        exec::Executor executor( Program( f.program ), f.config );

        PathAllocationProbe probe;
        const auto result = executor.run();
        const auto allocations = probe.finish();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = executor.num_states(),
            .expected = 1u
        } );
        // Allow page/tree allocation and fixed setup costs, not a transaction per byte.
        SYMSALA_CHECK( allocations.calls <= size / 16 + 128 );
        SYMSALA_CHECK( allocations.bytes <= 16 * size + 32768 );
    } );
}

SYMSALA_TEST( initializer_can_relocate_constant_backing_after_byte_initialization )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        ConstantInitializationFixture f( bits );
        const auto init = f.function( sala::Program::static_initializer_name() );
        const auto payload = f.constant( 0x44332211, 4 );
        const auto pointer = f.constant( 0, f.pointer_bytes() );
        const auto saved_pointer = f.global( f.pointer_bytes() );
        const auto data = f.global( 4 );
        f.empty_main();

        f.emit( init, 0, Opcode::ADDRESS, "cs", { pointer, data } );
        f.emit( init, 0, Opcode::COPY, "sc", { saved_pointer, pointer } );
        f.emit( init, 0, Opcode::STORE, "cc", { pointer, payload } );
        f.emit( init, 0, Opcode::RET );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        f.check_completed();
        const auto &globals = f.state().globals();
        const auto base = globals.statics.at( data ).numeral_u64();
        SYMSALA_CHECK( base.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.scalar( globals.constants.at( pointer ), f.pointer_bytes() ),
            .expected = *base
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.scalar( globals.statics.at( saved_pointer ), f.pointer_bytes() ),
            .expected = *base
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.scalar( globals.statics.at( data ), 4 ),
            .expected = 0x44332211u
        } );
    } );
}

SYMSALA_TEST( later_setup_failure_preserves_completed_constant_initialization )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        ConstantInitializationFixture f( bits );
        const auto bytes = f.pattern( 513 );
        const auto index = f.bytes_constant( bytes );
        f.global( f.config.layout.max() );
        f.empty_main();

        SYMSALA_CHECK_THROWS_AS( exc::ExecError, f.run() );
        f.check_incomplete( { .expected = mem::IncompleteKind::ResourceLimit } );
        f.check_constant( index, bytes );
        SYMSALA_CHECK( f.state().globals().statics.empty() );
    } );
}

} // namespace sala::sym::test
