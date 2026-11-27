#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/allocation.hpp"
#include "fixture/stack.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( stack_checkpoints_checkpoint_tokens_never_wrap_or_reuse_after_exhaustion )
{
    exec::State state( 0, mem::State{} );

    SYMSALA_CHECK( !state.new_stack_token( 0 ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = state.new_stack_token( 2 ),
        .expected = 1u,
    } );

    auto sibling = state;

    SYMSALA_CHECK_EQUAL( {
        .actual = state.new_stack_token( 2 ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = sibling.new_stack_token( 2 ),
        .expected = 2u,
    } );
    SYMSALA_CHECK( !state.new_stack_token( 2 ) );
    SYMSALA_CHECK( !state.new_stack_token( ~u64( 0 ) ) );
    SYMSALA_CHECK( !sibling.new_stack_token( 2 ) );
}

SYMSALA_TEST( stack_checkpoints_restore_keeps_earlier_dynamic_and_fixed_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, 4 } );
        const auto one = f.constant( 1, 1 );
        const auto four = f.constant( 4, 1 );
        const auto value = f.constant( 17, 4 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, four } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, value } );
        f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 2, one, four } );
        f.emit( main, 0, Opcode::STORE, "lc", { 2, value } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 1 } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 3, 0 } );
        const auto good = f.expect_equal( main, 0, { 3, Descriptor::LOCAL }, 17, 4 );
        f.emit( main, good, Opcode::LOAD, "ll", { 3, 2 } );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto &frame = f.state().frame();

        SYMSALA_CHECK_EQUAL( {
            .actual = frame.dynamic_scopes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = frame.checkpoints.size(),
            .expected = 1u,
        } );

        const auto &allocator = f.allocator( f.state() );
        const auto earlier = f.local_pointer( f.state(), 0 );
        const auto later = f.local_pointer( f.state(), 2 );

        SYMSALA_CHECK( allocator.find( earlier )->live );
        SYMSALA_CHECK( !allocator.find( later )->live );
    } );
}

SYMSALA_TEST( stack_checkpoints_nested_restore_reuse_and_later_token_invalidation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr, ptr } );
        const auto one = f.constant( 1, 1 );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 2, one, one } );
        f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 3, one, one } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 1 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 4, one, one } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 1 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 1 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::InvalidAccess,
        } );

        const auto &s = f.state();

        SYMSALA_CHECK_EQUAL( {
            .actual = s.terminal->location->instr,
            .expected = 8u,
        } );
        SYMSALA_CHECK( s.frame().dynamic_scopes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = s.frame().checkpoints.size(),
            .expected = 1u,
        } );

        for ( u32 i = 2; i < 5; ++i )
        {
            const auto address = f.local_pointer( s, i );
            const auto &allocator = f.allocator( s );

            SYMSALA_CHECK( !allocator.find( address )->live );
        }
    } );
}

SYMSALA_TEST( stack_checkpoints_copied_tokens_and_restore_without_allocations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::COPY, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 1 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
    } );
}

SYMSALA_TEST( stack_checkpoints_checkpoints_at_the_same_depth_are_still_distinct )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
        f.emit( main, 0, Opcode::COPY, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 2 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 5u,
        } );

        const auto &frame = f.state().frame();

        SYMSALA_CHECK_EQUAL( {
            .actual = frame.checkpoints.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( f.local_pointer( f.state(), 1 )
            != f.local_pointer( f.state(), 2 ) );
    } );
}

SYMSALA_TEST( stack_checkpoints_invalid_token )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto ptr = test::pointer_bytes( bits );

        for ( const auto invalid : { u64( 0 ), u64( 1234 ) } )
        {
            subtest( "invalid_token_" + std::to_string( invalid ), [ = ]
            {
                AllocationFixture f( bits );

                const auto main = f.function( "main", { ptr, ptr } );
                const auto one = f.constant( 1, 1 );
                const auto token = f.constant( invalid, ptr );

                f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
                f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, one, one } );
                f.emit( main, 0, Opcode::STACKRESTORE, "c", { token } );
                f.emit( main, 0, Opcode::RET );

                const auto run_result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = run_result,
                    .expected = exec::RunResult::Exhausted,
                } );

                f.check_fault( {
                    .expected = mem::FaultKind::InvalidAccess,
                } );

                const auto &frame = f.state().frame();

                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.checkpoints.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.dynamic_scopes.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.loc.instr,
                    .expected = 2u,
                } );

                const auto address = f.local_pointer( f.state(), 1 );
                const auto &allocator = f.allocator( f.state() );

                SYMSALA_CHECK( allocator.find( address )->live );
            } );
        }
    } );
}

SYMSALA_TEST( stack_checkpoints_callee_cannot_restore_a_callers_checkpoint )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto callee = f.function( "callee", {}, { ptr } );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { callee, 0 } );
        f.emit( main, 0, Opcode::RET );
        f.emit( callee, 0, Opcode::STACKRESTORE, "p", { 0 } );
        f.emit( callee, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frames.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frames[ 0 ].checkpoints.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->func,
            .expected = callee,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_tokens_from_returned_frames_are_dead )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto callee = f.function( "callee", { ptr }, { ptr } );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 2 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { callee, 1 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, 0, Opcode::RET );
        f.emit( callee, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( callee, 0, Opcode::STORE, "pl", { 0, 0 } );
        f.emit( callee, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frames.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->func,
            .expected = main,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 3u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_callee_restore_preserves_caller_checkpoints_and_allocations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 4 } );
        const auto callee = f.function( "callee", { ptr, ptr }, { ptr } );
        const auto one = f.constant( 1, 1 );
        const auto four = f.constant( 4, 1 );
        const auto value = f.constant( 17, 4 );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, one, four } );
        f.emit( main, 0, Opcode::CALL, "fl", { callee, 1 } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 2, 1 } );

        const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 17, 4 );
        f.emit( main, good, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, good, Opcode::RET );
        f.emit( callee, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( callee, 0, Opcode::ALLOCA, "lcc", { 1, one, four } );
        f.emit( callee, 0, Opcode::STORE, "pc", { 0, value } );
        f.emit( callee, 0, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( callee, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
    } );
}

SYMSALA_TEST( stack_checkpoints_restore_is_isolated_between_forks )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 4, ptr } );
        const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
        f.program.function_ref( nondet ).set_external( true );
        const auto one = f.constant( 1, 1 );
        const auto restore = f.block( main );
        const auto keep = f.block( main );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, one, one } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 3, 2 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 3 } );
        f.emit( main, 0, Opcode::BRANCH, "l", { 2 } );

        auto &branch = f.program.function_ref( main ).basic_block_ref( 0 );
        branch.push_back_successor( restore );
        branch.push_back_successor( keep );
        f.emit( main, restore, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, restore, Opcode::HALT );
        f.emit( main, keep, Opcode::HALT );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );

        unsigned retired = 0;
        unsigned live = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );

            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Error,
            } );
            SYMSALA_CHECK( state.terminal->error.is_program_error() );

            const auto &frame = state.frame();
            const auto address = f.local_pointer( state, 1 );
            const auto *object = f.allocator( state ).find( address );

            SYMSALA_CHECK_EQUAL( {
                .actual = frame.checkpoints.size(),
                .expected = 1u,
            } );

            if ( frame.loc.block == restore )
            {
                ++retired;
                SYMSALA_CHECK( frame.dynamic_scopes.empty() );
                SYMSALA_CHECK( !object->live );
            }
            else
            {
                ++live;
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.dynamic_scopes.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK( object->live );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = retired,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = live,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_symbolic_restore_keeps_both_matches_and_invalid_alternative )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr, 4, ptr, ptr } );
        const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
        f.program.function_ref( nondet ).set_external( true );
        const auto one = f.constant( 1, 1 );

        f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 2, one, one } );
        f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 3, one, one } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 6, 4 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 6 } );
        f.emit( main, 0, Opcode::I2P, "ll", { 5, 4 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 5 } );
        f.emit( main, 0, Opcode::HALT );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 3u,
        } );

        unsigned older = 0;
        unsigned newer = 0;
        unsigned invalid = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );

            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Error,
            } );

            const auto &frame = state.frame();
            const auto &allocator = f.allocator( state );
            const auto first = f.local_pointer( state, 2 );
            const auto second = f.local_pointer( state, 3 );

            if ( state.terminal->error.is_fault() )
            {
                ++invalid;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->error.fault().kind,
                    .expected = mem::FaultKind::InvalidAccess,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.loc.instr,
                    .expected = 7u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.dynamic_scopes.size(),
                    .expected = 2u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.checkpoints.size(),
                    .expected = 2u,
                } );
                SYMSALA_CHECK( allocator.find( first )->live );
                SYMSALA_CHECK( allocator.find( second )->live );
            }
            else
            {
                SYMSALA_CHECK( state.terminal->error.is_program_error() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = frame.loc.instr,
                    .expected = 8u,
                } );
                SYMSALA_CHECK( !allocator.find( second )->live );

                if ( frame.checkpoints.size() == 1 )
                {
                    ++older;
                    SYMSALA_CHECK( frame.dynamic_scopes.empty() );
                    SYMSALA_CHECK( !allocator.find( first )->live );
                }
                else
                {
                    ++newer;
                    SYMSALA_CHECK_EQUAL( {
                        .actual = frame.checkpoints.size(),
                        .expected = 2u,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = frame.dynamic_scopes.size(),
                        .expected = 1u,
                    } );
                    SYMSALA_CHECK( allocator.find( first )->live );
                }
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = older,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = newer,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = invalid,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_restore_retires_symbolic_objects_but_not_fixed_frame_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { 4, ptr, ptr, ptr, ptr } );
        const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
        f.program.function_ref( nondet ).set_external( true );
        const auto mask = f.constant( 3, 4 );
        const auto one = f.constant( 1, 4 );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
        f.emit( main, 0, Opcode::AND, "llc", { 0, 0, mask }, "u" );
        f.emit( main, 0, Opcode::ADD, "llc", { 0, 0, one }, "u" );
        f.emit( main, 0, Opcode::STACKSAVE, "l", { 2 } );
        f.emit( main, 0, Opcode::ALLOCA, "llc", { 3, 0, one } );
        f.emit( main, 0, Opcode::ALLOCA, "llc", { 4, 0, one } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 2 } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 2 } );
        f.emit( main, 0, Opcode::HALT );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 1u,
        } );

        f.failure< exec::ProgramError >();
        const auto &frame = f.state().frame();

        SYMSALA_CHECK( frame.dynamic_scopes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = frame.checkpoints.size(),
            .expected = 1u,
        } );

        const auto &allocator = f.allocator( f.state() );

        SYMSALA_CHECK( allocator.is_symbolic() );

        unsigned retired = 0;
        for ( const auto &object : allocator.symbolic().allocations() )
        {
            if ( object.duration != mem::StorageDuration::Stack )
                continue;

            if ( object.scope == frame.scope )
                SYMSALA_CHECK( object.alive.is_true() );
            else
            {
                ++retired;
                SYMSALA_CHECK( object.alive.is_false() );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = retired,
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_symbolic_token_with_only_live_values_has_no_invalid_arm )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StackEvaluatorFixture f( bits );

        f.state->frame().checkpoints = { { 1, 0 }, { 2, 0 } };
        const auto choose = f.ctx.fresh( "choose_checkpoint", f.ctx.bool_sort() );
        const auto token = ite( choose, f.ctx.bv_val( 1, bits ), f.ctx.bv_val( 2, bits ) );
        f.set_local( 0, token );
        f.add( Opcode::STACKRESTORE, { { 0, Descriptor::LOCAL } } );
        const auto outcomes = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 2u,
        } );

        unsigned earlier = 0;
        unsigned later = 0;
        for ( const auto &arm : outcomes )
        {
            SYMSALA_CHECK( !arm.is_error() );
            SYMSALA_CHECK( result_is< exec::eval::Advance >( arm.result ) );

            if ( arm.state->frame().checkpoints.size() == 1 )
                ++earlier;
            else
            {
                ++later;
                SYMSALA_CHECK_EQUAL( {
                    .actual = arm.state->frame().checkpoints.size(),
                    .expected = 2u,
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = earlier,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = later,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_uninitialized_token_faults_without_changing_scopes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto one = f.constant( 1, 1 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, one, one } );
        f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::Uninitialized,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().dynamic_scopes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.state().frame().checkpoints.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_save_destination_width )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto save : { false, true } )
        {
            subtest( ( save
                ? "save_destination_width"
                : "restore_token_width" ), [ = ]
            {
                AllocationFixture f( bits );

                const auto main = f.function( "main", { 2 } );
                const auto invalid = f.constant( 1, 2 );

                if ( save )
                    f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
                else
                    f.emit( main, 0, Opcode::STACKRESTORE, "c", { invalid } );
                f.emit( main, 0, Opcode::RET );

                const auto run_result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = run_result,
                    .expected = exec::RunResult::Incomplete,
                } );

                f.check_incomplete( {
                    .expected = mem::IncompleteKind::Unsupported,
                } );
                SYMSALA_CHECK( f.state().frame().checkpoints.empty() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.instr,
                    .expected = 0u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( stack_checkpoints_save_resource_failure_does_not_publish_a_checkpoint )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StackEvaluatorFixture f( bits );

        f.add( Opcode::STACKSAVE, { { 0, Descriptor::LOCAL } } );
        SYMSALA_CHECK( f.state->new_stack_token( 1 ) );

        const auto outcomes = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes[ 0 ].is_error() );

        const auto &failure = outcomes[ 0 ].error();

        SYMSALA_CHECK_EQUAL( {
            .actual = failure.error.incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK( f.state->frame().checkpoints.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( stack_checkpoints_failed_save_write_does_not_publish_a_checkpoint )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StackEvaluatorFixture f( bits );

        f.add( Opcode::STACKSAVE, { { 0, Descriptor::LOCAL } } );
        f.state->frame().locals[ 0 ] = f.ctx.bv_zero( bits );

        const auto outcomes = f.step();

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes[ 0 ].is_error() );

        const auto &failure = outcomes[ 0 ].error();

        SYMSALA_CHECK_EQUAL( {
            .actual = failure.error.fault().kind,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK( f.state->frame().checkpoints.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

} // namespace sala::sym::test
