#include "framework.hpp"
#include "fixture/allocation.hpp"
#include "fixture/stack.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( stack_checkpoints )
{
    subtest( "checkpoint_tokens_never_wrap_or_reuse_after_exhaustion", []
    {
        exec::State state( 0, mem::State{} );
        SYMSALA_CHECK( !state.new_stack_token( 0 ) );
        SYMSALA_CHECK_EQUAL( state.new_stack_token( 2 ), 1u );

        auto sibling = state;
        SYMSALA_CHECK_EQUAL( state.new_stack_token( 2 ), 2u );
        SYMSALA_CHECK_EQUAL( sibling.new_stack_token( 2 ), 2u );
        SYMSALA_CHECK( !state.new_stack_token( 2 ) );
        SYMSALA_CHECK( !state.new_stack_token( ~u64( 0 ) ) );
        SYMSALA_CHECK( !sibling.new_stack_token( 2 ) );
    } );

    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';
        const auto ptr = bits / 8;

        subtest( prefix + "restore_keeps_earlier_dynamic_and_fixed_storage", [ = ]
        {
            AllocationFixture f( bits );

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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::UseAfterLifetime );
            const auto &frame = f.state().frame();
            SYMSALA_CHECK_EQUAL( frame.dynamic_scopes.size(), 1u );
            SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 1u );

            const auto &allocator = mem::memory_data( f.state().mem ).allocator;
            const auto earlier = f.pointer_value( f.state(), frame.locals[ 0 ] );
            const auto later = f.pointer_value( f.state(), frame.locals[ 2 ] );
            SYMSALA_CHECK( allocator.find( earlier )->live );
            SYMSALA_CHECK( !allocator.find( later )->live );
        } );

        subtest( prefix + "nested_restore_reuse_and_later_token_invalidation", [ = ]
        {
            AllocationFixture f( bits );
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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::InvalidAccess );
            const auto &s = f.state();

            SYMSALA_CHECK_EQUAL( s.terminal->location->instr, 8u );
            SYMSALA_CHECK( s.frame().dynamic_scopes.empty() );
            SYMSALA_CHECK_EQUAL( s.frame().checkpoints.size(), 1u );

            for ( u32 i = 2; i < 5; ++i )
            {
                const auto address = f.pointer_value( s, s.frame().locals[ i ] );
                const auto &allocator = mem::memory_data( s.mem ).allocator;
                SYMSALA_CHECK( !allocator.find( address )->live );
            }
        } );

        subtest( prefix + "copied_tokens_and_restore_without_allocations", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr } );
            f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
            f.emit( main, 0, Opcode::COPY, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::STACKRESTORE, "l", { 1 } );
            f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );

        subtest( prefix + "checkpoints_at_the_same_depth_are_still_distinct", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr, ptr } );
            f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
            f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
            f.emit( main, 0, Opcode::COPY, "ll", { 2, 1 } );
            f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
            f.emit( main, 0, Opcode::STACKSAVE, "l", { 1 } );
            f.emit( main, 0, Opcode::STACKRESTORE, "l", { 2 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 5u );

            const auto &frame = f.state().frame();
            SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 2u );
            SYMSALA_CHECK( f.pointer_value( f.state(), frame.locals[ 1 ] )
                != f.pointer_value( f.state(), frame.locals[ 2 ] ) );
        } );

        for ( const auto invalid : { u64( 0 ), u64( 1234 ) } )
        {
            subtest( prefix + "invalid_token_" + std::to_string( invalid ), [ = ]
            {
                AllocationFixture f( bits );
                const auto main = f.function( "main", { ptr, ptr } );
                const auto one = f.constant( 1, 1 );
                const auto token = f.constant( invalid, ptr );
                f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
                f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, one, one } );
                f.emit( main, 0, Opcode::STACKRESTORE, "c", { token } );
                f.emit( main, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

                f.fault( mem::FaultKind::InvalidAccess );
                const auto &frame = f.state().frame();
                SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 1u );
                SYMSALA_CHECK_EQUAL( frame.dynamic_scopes.size(), 1u );
                SYMSALA_CHECK_EQUAL( frame.loc.instr, 2u );

                const auto address = f.pointer_value( f.state(), frame.locals[ 1 ] );
                const auto &allocator = mem::memory_data( f.state().mem ).allocator;
                SYMSALA_CHECK( allocator.find( address )->live );
            } );
        }

        subtest( prefix + "callee_cannot_restore_a_callers_checkpoint", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr } );
            const auto callee = f.function( "callee", {}, { ptr } );
            f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
            f.emit( main, 0, Opcode::CALL, "fl", { callee, 0 } );
            f.emit( main, 0, Opcode::RET );
            f.emit( callee, 0, Opcode::STACKRESTORE, "p", { 0 } );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 2u );
            SYMSALA_CHECK_EQUAL( f.state().frames[ 0 ].checkpoints.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, callee );
        } );

        subtest( prefix + "tokens_from_returned_frames_are_dead", [ = ]
        {
            AllocationFixture f( bits );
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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, main );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 3u );
        } );

        subtest( prefix + "callee_restore_preserves_caller_checkpoints_and_allocations", [ = ]
        {
            AllocationFixture f( bits );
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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );

        subtest( prefix + "restore_is_isolated_between_forks", [ = ]
        {
            AllocationFixture f( bits );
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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );

            unsigned retired = 0;
            unsigned live = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                SYMSALA_CHECK_EQUAL( state.status(), exec::State::Status::Error );
                SYMSALA_CHECK( state.terminal->error.is_program_error() );

                const auto &frame = state.frame();
                const auto address = f.pointer_value( state, frame.locals[ 1 ] );
                const auto *object = mem::memory_data( state.mem ).allocator.find( address );
                SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 1u );

                if ( frame.loc.block == restore )
                {
                    ++retired;
                    SYMSALA_CHECK( frame.dynamic_scopes.empty() );
                    SYMSALA_CHECK( !object->live );
                }
                else
                {
                    ++live;
                    SYMSALA_CHECK_EQUAL( frame.dynamic_scopes.size(), 1u );
                    SYMSALA_CHECK( object->live );
                }
            }

            SYMSALA_CHECK_EQUAL( retired, 1u );
            SYMSALA_CHECK_EQUAL( live, 1u );
        } );

        subtest( prefix + "symbolic_restore_keeps_both_matches_and_invalid_alternative", [ = ]
        {
            AllocationFixture f( bits );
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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 3u );

            unsigned older = 0;
            unsigned newer = 0;
            unsigned invalid = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                SYMSALA_CHECK_EQUAL( state.status(), exec::State::Status::Error );

                const auto &frame = state.frame();
                const auto &allocator = mem::memory_data( state.mem ).allocator;
                const auto first = f.pointer_value( state, frame.locals[ 2 ] );
                const auto second = f.pointer_value( state, frame.locals[ 3 ] );

                if ( state.terminal->error.is_fault() )
                {
                    ++invalid;
                    SYMSALA_CHECK_EQUAL( state.terminal->error.fault().kind,
                        mem::FaultKind::InvalidAccess );
                    SYMSALA_CHECK_EQUAL( frame.loc.instr, 7u );
                    SYMSALA_CHECK_EQUAL( frame.dynamic_scopes.size(), 2u );
                    SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 2u );
                    SYMSALA_CHECK( allocator.find( first )->live );
                    SYMSALA_CHECK( allocator.find( second )->live );
                }
                else
                {
                    SYMSALA_CHECK( state.terminal->error.is_program_error() );
                    SYMSALA_CHECK_EQUAL( frame.loc.instr, 8u );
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
                        SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 2u );
                        SYMSALA_CHECK_EQUAL( frame.dynamic_scopes.size(), 1u );
                        SYMSALA_CHECK( allocator.find( first )->live );
                    }
                }
            }

            SYMSALA_CHECK_EQUAL( older, 1u );
            SYMSALA_CHECK_EQUAL( newer, 1u );
            SYMSALA_CHECK_EQUAL( invalid, 1u );
        } );

        subtest( prefix + "restore_retires_symbolic_objects_but_not_fixed_frame_storage", [ = ]
        {
            AllocationFixture f( bits );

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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );

            f.failure< exec::ProgramError >();
            const auto &frame = f.state().frame();
            SYMSALA_CHECK( frame.dynamic_scopes.empty() );
            SYMSALA_CHECK_EQUAL( frame.checkpoints.size(), 1u );

            const auto &allocator = mem::memory_data( f.state().mem ).allocator;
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

            SYMSALA_CHECK_EQUAL( retired, 2u );
        } );

        subtest( prefix + "symbolic_token_with_only_live_values_has_no_invalid_arm", [ = ]
        {
            StackEvaluatorFixture f( bits );

            f.state->frame().checkpoints = { { 1, 0 }, { 2, 0 } };
            const auto choose = f.ctx.fresh( "choose_checkpoint", f.ctx.bool_sort() );
            const auto token = ite( choose, f.ctx.bv_val( 1, bits ), f.ctx.bv_val( 2, bits ) );
            f.set_local( 0, token );
            f.add( Opcode::STACKRESTORE, { { 0, Descriptor::LOCAL } } );
            const auto outcomes = f.step();

            SYMSALA_CHECK_EQUAL( outcomes.size(), 2u );
            SYMSALA_CHECK_EQUAL( f.states.states().size(), 2u );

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
                    SYMSALA_CHECK_EQUAL( arm.state->frame().checkpoints.size(), 2u );
                }
            }

            SYMSALA_CHECK_EQUAL( earlier, 1u );
            SYMSALA_CHECK_EQUAL( later, 1u );
        } );

        subtest( prefix + "uninitialized_token_faults_without_changing_scopes", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr } );
            const auto one = f.constant( 1, 1 );

            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, one, one } );
            f.emit( main, 0, Opcode::STACKRESTORE, "l", { 0 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().frame().dynamic_scopes.size(), 1u );
            SYMSALA_CHECK( f.state().frame().checkpoints.empty() );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 1u );
        } );

        for ( const auto save : { false, true } )
        {
            subtest( prefix + ( save
                ? "save_destination_width" : "restore_token_width" ), [ = ]
            {
                AllocationFixture f( bits );
                const auto main = f.function( "main", { 2 } );
                const auto invalid = f.constant( 1, 2 );

                if ( save )
                    f.emit( main, 0, Opcode::STACKSAVE, "l", { 0 } );
                else
                    f.emit( main, 0, Opcode::STACKRESTORE, "c", { invalid } );
                f.emit( main, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );

                f.incomplete();
                SYMSALA_CHECK( f.state().frame().checkpoints.empty() );
                SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 0u );
            } );
        }

        subtest( prefix + "save_resource_failure_does_not_publish_a_checkpoint", [ = ]
        {
            StackEvaluatorFixture f( bits );
            f.add( Opcode::STACKSAVE, { { 0, Descriptor::LOCAL } } );
            SYMSALA_CHECK( f.state->new_stack_token( 1 ) );

            const auto outcomes = f.step();
            SYMSALA_CHECK_EQUAL( outcomes.size(), 1u );
            SYMSALA_CHECK( outcomes[ 0 ].is_error() );

            const auto &failure = outcomes[ 0 ].error();
            SYMSALA_CHECK_EQUAL( failure.error.incomplete().kind,
                mem::IncompleteKind::ResourceLimit );
            SYMSALA_CHECK( f.state->frame().checkpoints.empty() );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );

        subtest( prefix + "failed_save_write_does_not_publish_a_checkpoint", [ = ]
        {
            StackEvaluatorFixture f( bits );
            f.add( Opcode::STACKSAVE, { { 0, Descriptor::LOCAL } } );
            f.state->frame().locals[ 0 ] = f.ctx.bv_zero( bits );

            const auto outcomes = f.step();
            SYMSALA_CHECK_EQUAL( outcomes.size(), 1u );
            SYMSALA_CHECK( outcomes[ 0 ].is_error() );

            const auto &failure = outcomes[ 0 ].error();
            SYMSALA_CHECK_EQUAL( failure.error.fault().kind,
                mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK( f.state->frame().checkpoints.empty() );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );
    }
}

} // namespace sala::sym::test
