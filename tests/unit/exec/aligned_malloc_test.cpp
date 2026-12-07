#include "fixture/combinations.hpp"
#include "fixture/external_heap.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( aligned_or_null )
{
    const std::array policies = { AllocFail::Never, AllocFail::MayFail };
    for_subtests( combinations( pointer_widths, policies ),
        [ & ]( u32 bits, AllocFail policy )
    {
        ExternalHeapFixture f( bits );

        f.config.alloc_failure = policy;
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto saved = f.global( ptr );
        const auto page = f.constant( 4096, ptr );
        const auto size = f.constant( 81920, ptr );
        f.emit( main, 0, Opcode::COPY, "lc", { 0, page } );
        f.emit( main, 0, Opcode::ALIGNED_MALLOC, "slc", { saved, 0, size } );
        f.emit( main, 0, Opcode::FREE, "s", { saved } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        unsigned allocated = 0, nulls = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            const auto base = f.static_pointer( state, saved );
            const auto heap = f.heap_records( state );
            if ( !base )
            {
                ++nulls;
                SYMSALA_CHECK( heap.empty() );
                continue;
            }
            ++allocated;
            SYMSALA_CHECK_EQUAL( {
                .actual = base % 4096,
                .expected = 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = heap.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = heap[ 0 ].size.numeral_u64(),
                .expected = 81920u,
            } );
            SYMSALA_CHECK( heap[ 0 ].alive.is_false() );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = allocated,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = nulls,
            .expected = policy == AllocFail::MayFail ? 1u : 0u,
        } );
    } );
}

SYMSALA_TEST( invalid_requests )
{
    using Request = std::pair< u64, u64 >;
    const std::array requests = { Request{ 0, 8 }, Request{ 3, 6 },
        Request{ 16, 0 }, Request{ 16, 17 } };
    for_subtests( combinations( pointer_widths, requests ),
        [ & ]( u32 bits, Request request )
    {
        ExternalHeapFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main" );
        const auto saved = f.global( ptr );
        const auto a = f.constant( request.first, ptr );
        const auto size = f.constant( request.second, ptr );
        f.emit( main, 0, Opcode::ALIGNED_MALLOC, "scc", { saved, a, size } );
        f.emit( main, 0, Opcode::RET );

        f.run();

        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), saved ),
            .expected = 0u,
        } );
        SYMSALA_CHECK( f.heap_records( f.state() ).empty() );
    } );
}

SYMSALA_TEST( symbolic_size )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        ExternalHeapFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4, ptr, 1, 1 } );
        const auto input = f.external( "__VERIFIER_nondet_uint", { ptr } );
        const auto saved = f.global( ptr );
        const auto one = f.constant( 1, ptr );
        const auto a = f.constant( 16, ptr );
        const auto zero = f.constant( 0, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 0 } );
        f.emit( main, 0, Opcode::I2P, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::AND, "llc", { 2, 2, one } );
        f.emit( main, 0, Opcode::ADD, "llc", { 2, 2, a } );
        f.emit( main, 0, Opcode::ALIGNED_MALLOC, "scl", { saved, a, 2 } );
        f.emit( main, 0, Opcode::EQUAL, "llc", { 3, 2, a }, "u" );
        f.emit( main, 0, Opcode::UNEQUAL, "lsc", { 4, saved, zero }, "u" );
        f.emit( main, 0, Opcode::EQUAL, "lll", { 4, 3, 4 }, "u" );
        const auto good = f.expect_equal( main, 0, { 4, Descriptor::LOCAL }, 1, 1 );
        f.emit( main, good, Opcode::FREE, "s", { saved } );
        f.emit( main, good, Opcode::RET );

        f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state( i ).status(),
                .expected = exec::State::Status::Completed,
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_alignment )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        ExternalHeapFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4, ptr } );
        const auto input = f.external( "__VERIFIER_nondet_uint", { ptr } );
        const auto saved = f.global( ptr );
        const auto size = f.constant( 4096, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 0 } );
        f.emit( main, 0, Opcode::I2P, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::ALIGNED_MALLOC, "slc", { saved, 2, size } );
        f.emit( main, 0, Opcode::RET );

        f.run();

        f.check_incomplete();
        SYMSALA_CHECK( f.heap_records( f.state() ).empty() );
    } );
}

} // namespace sala::sym::test
