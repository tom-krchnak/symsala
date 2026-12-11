#include "exec/fixture/frame_memory.hpp"
#include "exec/fixture/executor.hpp"
#include "fixture/combinations.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( frame_history_restore_retires_only_the_selected_memory_suffix_across_chunks )
{
    const std::array checkpoints = { 0u, 15u, 31u, 32u, 33u, 63u, 64u };

    for_subtests( combinations( pointer_widths, checkpoints ),
        [ & ]( u32 bits, u32 checkpoint )
    {
        FrameMemoryFixture f( bits, 65 );
        auto &child = f.states.fork( *f.state );
        const auto token = f.token( *f.state, checkpoint );
        const auto outcomes = f.memory->restore_stack( child, token );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( outcomes[ 0 ].result.has_value() );
        auto &restored = *outcomes[ 0 ].state;
        f.check_prefix( restored, checkpoint + 1 );
        f.check_prefix( *f.state, 65 );

        const auto repeated = f.memory->restore_stack( restored, token );
        SYMSALA_CHECK_EQUAL( {
            .actual = repeated.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( repeated[ 0 ].result.has_value() );
        f.check_prefix( *repeated[ 0 ].state, checkpoint + 1 );
        if ( checkpoint < 64 )
        {
            const auto invalid = f.memory->restore_stack( restored,
                f.token( *f.state, checkpoint + 1 ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = invalid.size(),
                .expected = 1u
            } );
            SYMSALA_CHECK( !invalid[ 0 ].result.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = invalid[ 0 ].result.error().fault().kind,
                .expected = mem::FaultKind::InvalidAccess
            } );
            f.check_prefix( restored, checkpoint + 1 );
        }
    } );
}

SYMSALA_TEST( symbolic_stack_tokens_restore_independent_memory_and_history_prefixes )
{
    for_subtests( combinations( pointer_widths ), [ & ]( u32 bits )
    {
        FrameMemoryFixture f( bits, 65 );
        auto &snapshot = f.states.fork( *f.state );
        const auto choose = f.ctx.fresh( "checkpoint", f.ctx.bool_sort() );
        const auto token = ite( choose, f.token( snapshot, 30 ), f.token( snapshot, 32 ) );
        const auto outcomes = f.memory->restore_stack( *f.state, token );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 2u
        } );
        u32 earlier = 0;
        u32 later = 0;
        for ( const auto &outcome : outcomes )
        {
            SYMSALA_CHECK( outcome.result.has_value() );
            const auto retained = outcome.state->frame().checkpoints.size();
            if ( retained == 31 )
                ++earlier;
            else
            {
                ++later;
                SYMSALA_CHECK_EQUAL( {
                    .actual = retained,
                    .expected = 33u
                } );
            }
            f.check_prefix( *outcome.state, retained );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = earlier,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = later,
            .expected = 1u
        } );
        f.check_prefix( snapshot, 65 );
    } );
}

SYMSALA_TEST( deep_execution_returns_resume_each_caller_and_retire_the_callee_scopes )
{
    const std::array depths = { 33u, 65u };

    for_subtests( combinations( pointer_widths, depths ), [ & ]( u32 bits, u32 depth )
    {
        ExecutorFixture f( bits );
        std::vector< u32 > functions;
        for ( u32 i = 0; i < depth; ++i )
            functions.push_back( f.function( i == 0 ? "main" : "callee_" + std::to_string( i ), { 4 } ) );
        for ( u32 i = 0; i < depth; ++i )
        {
            if ( i + 1 < depth )
                f.emit( functions[ i ], 0, Opcode::CALL, "f", { functions[ i + 1 ] } );
            f.emit( functions[ i ], 0, i == 0 ? Opcode::HALT : Opcode::RET );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        f.failure< exec::ProgramError >();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frames.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.func,
            .expected = functions.front()
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 1u
        } );
        auto ledger = f.allocator( f.state() );
        auto &ctx = f.state().frame().locals()[ 0 ].ctx();
        ledger.promote( ctx, f.config.layout );
        u32 live = 0;
        u32 retired = 0;
        for ( const auto &object : ledger.symbolic().allocations() )
        {
            SYMSALA_CHECK( object.duration == mem::StorageDuration::Stack );
            if ( object.alive.is_true() )
                ++live;
            else
            {
                SYMSALA_CHECK( object.alive.is_false() );
                ++retired;
            }
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = live,
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = retired,
            .expected = depth - 1
        } );
    } );
}

} // namespace sala::sym::test
