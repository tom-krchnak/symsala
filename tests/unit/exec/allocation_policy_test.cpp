#include "framework.hpp"
#include "fixture/allocation.hpp"
#include "fixture/allocation_policy.hpp"

#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( allocation_failure_policy )
{
    SYMSALA_CHECK_EQUAL( ExecConfig{}.alloc_failure, AllocFail::Never );

    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';
        const auto ptr = bits / 8;
        const auto max = bits == 32 ? u64( std::numeric_limits< u32 >::max() )
            : std::numeric_limits< u64 >::max();

        for ( const auto size : { 0u, 4u } )
        {
            subtest( prefix + "heap_success_and_null_" + std::to_string( size ), [ = ]
            {
                AllocationPolicyFixture f( bits );
                f.set_local( 1, 17 );
                const auto before = mem::memory_data( f.state->mem ).allocator.size();
                auto arms = f.heap( *f.state, f.extent( size ) );
                SYMSALA_CHECK_EQUAL( arms.size(), 2u );

                unsigned success = 0;
                unsigned failed = 0;
                for ( auto &arm : arms )
                {
                    SYMSALA_CHECK( arm.result.has_value() );
                    SYMSALA_CHECK( f.feasible( *arm.state ) );
                    SYMSALA_CHECK_EQUAL( f.memory->load( *arm.state,
                        arm.state->frame().locals[ 1 ], 4 ).numeral_u64(), 17u );

                    const auto address = *arm.result.value().numeral_u64();
                    const auto &allocator = mem::memory_data( arm.state->mem ).allocator;

                    if ( address == 0 )
                    {
                        ++failed;
                        SYMSALA_CHECK_EQUAL( allocator.size(), before );
                    }
                    else
                    {
                        ++success;
                        SYMSALA_CHECK_EQUAL( allocator.size(), before + 1 );
                        SYMSALA_CHECK_EQUAL( allocator.find( address )->size, size );
                        SYMSALA_CHECK_EQUAL( allocator.find( address )->duration,
                            mem::StorageDuration::Heap );
                    }

                    SYMSALA_CHECK( arm.state->inputs.empty() );
                }

                SYMSALA_CHECK_EQUAL( success, 1u );
                SYMSALA_CHECK_EQUAL( failed, 1u );
            } );
        }

        subtest( prefix + "never_fail_does_not_create_a_choice", [ = ]
        {
            AllocationPolicyFixture f( bits, AllocFail::Never );
            const auto arms = f.heap( *f.state, f.extent( 4 ) );
            SYMSALA_CHECK_EQUAL( arms.size(), 1u );
            SYMSALA_CHECK( arms[ 0 ].result.has_value() );
            SYMSALA_CHECK( *arms[ 0 ].result.value().numeral_u64() != 0 );
            SYMSALA_CHECK( f.state->path_cond.constraints().empty() );
        } );

        subtest( prefix + "zero_initialization_is_only_installed_on_success", [ = ]
        {
            AllocationPolicyFixture f( bits );
            const auto before = mem::memory_data( f.state->mem ).allocator.size();
            auto arms = f.heap( *f.state, f.extent( 4 ), mem::InitialContents::Zero );
            SYMSALA_CHECK_EQUAL( arms.size(), 2u );

            for ( auto &arm : arms )
            {
                SYMSALA_CHECK( arm.result.has_value() );

                const auto address = *arm.result.value().numeral_u64();
                if ( address != 0 )
                {
                    SYMSALA_CHECK_EQUAL( f.memory->load( *arm.state,
                        arm.result.value(), 4 ).numeral_u64(), 0u );
                }
                else
                {
                    SYMSALA_CHECK_EQUAL( mem::memory_data(
                        arm.state->mem ).allocator.size(), before );
                }
            }
        } );

        subtest( prefix + "null_does_not_hide_capacity_incompleteness", [ = ]
        {
            AllocationPolicyFixture f( bits );
            const auto before = mem::memory_data( f.state->mem ).allocator.size();
            const auto arms = f.heap( *f.state, f.extent( max ) );
            SYMSALA_CHECK_EQUAL( arms.size(), 2u );

            unsigned nulls = 0;
            unsigned incomplete = 0;
            for ( const auto &arm : arms )
            {
                SYMSALA_CHECK( f.feasible( *arm.state ) );
                SYMSALA_CHECK_EQUAL( mem::memory_data(
                    arm.state->mem ).allocator.size(), before );

                if ( arm.result.has_value() )
                {
                    ++nulls;
                    SYMSALA_CHECK_EQUAL( arm.result.value().numeral_u64(), 0u );
                }
                else
                {
                    ++incomplete;
                    SYMSALA_CHECK_EQUAL( arm.result.error().incomplete().kind,
                        mem::IncompleteKind::ResourceLimit );
                }
            }

            SYMSALA_CHECK_EQUAL( nulls, 1u );
            SYMSALA_CHECK_EQUAL( incomplete, 1u );
            SYMSALA_CHECK_EXPR( f.solvers, arms[ 0 ].guard, !arms[ 1 ].guard );
        } );

        subtest( prefix + "symbolic_size_keeps_three_distinct_outcomes", [ = ]
        {
            AllocationPolicyFixture f( bits );
            const auto size = f.ctx.fresh( "allocation_size", f.ctx.bv_sort( bits ) );
            const auto arms = f.heap( *f.state, size );
            SYMSALA_CHECK_EQUAL( arms.size(), 3u );

            unsigned success = 0;
            unsigned nulls = 0;
            unsigned incomplete = 0;
            for ( const auto &arm : arms )
            {
                SYMSALA_CHECK( f.feasible( *arm.state ) );
                const auto &allocator = mem::memory_data( arm.state->mem ).allocator;

                if ( !arm.result.has_value() )
                {
                    ++incomplete;
                    SYMSALA_CHECK_EQUAL( arm.result.error().incomplete().kind,
                        mem::IncompleteKind::ResourceLimit );
                    SYMSALA_CHECK( allocator.is_concrete() );
                }
                else if ( arm.result.value().numeral_u64() == 0 )
                {
                    ++nulls;
                    SYMSALA_CHECK( allocator.is_concrete() );
                }
                else
                {
                    ++success;
                    SYMSALA_CHECK( allocator.is_symbolic() );
                }
            }

            SYMSALA_CHECK_EQUAL( success, 1u );
            SYMSALA_CHECK_EQUAL( nulls, 1u );
            SYMSALA_CHECK_EQUAL( incomplete, 1u );
        } );

        subtest( prefix + "independent_allocations_have_all_four_choice_combinations", [ = ]
        {
            AllocationPolicyFixture f( bits );
            auto first = f.heap( *f.state, f.extent( 4 ) );
            unsigned combinations = 0;
            for ( auto &arm : first )
            {
                const bool a = arm.result.value().numeral_u64() != 0;
                auto second = f.heap( *arm.state, f.extent( 4 ) );
                SYMSALA_CHECK_EQUAL( second.size(), 2u );
                for ( const auto &next : second )
                {
                    SYMSALA_CHECK( f.feasible( *next.state ) );
                    const bool b = next.result.value().numeral_u64() != 0;
                    combinations |= 1u << ( unsigned( a ) * 2 + unsigned( b ) );
                }
            }
            SYMSALA_CHECK_EQUAL( combinations, 15u );
            SYMSALA_CHECK_EQUAL( f.states.states().size(), 4u );
        } );

        for ( const auto capacity : { false, true } )
        {
            const auto name = capacity
                ? "realloc_capacity_preserves_old_object"
                : "realloc_null_preserves_old_object";

            subtest( prefix + name, [ = ]
            {
                AllocationPolicyFixture f( bits );
                const auto old = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.extent( 4 ) } );
                f.memory->store( *f.state, old, 4, f.ctx.bv_val( 0x12345678, 32 ) );
                const auto base = *old.numeral_u64();
                auto arms = f.resize( old, f.extent( capacity ? max : 8 ) );
                SYMSALA_CHECK_EQUAL( arms.size(), 2u );

                unsigned nulls = 0;
                for ( auto &arm : arms )
                {
                    SYMSALA_CHECK( f.feasible( *arm.state ) );
                    const auto &data = mem::memory_data( arm.state->mem );

                    if ( !arm.result.has_value() )
                    {
                        SYMSALA_CHECK( capacity );
                        SYMSALA_CHECK_EQUAL( arm.result.error().incomplete().kind,
                            mem::IncompleteKind::ResourceLimit );
                        SYMSALA_CHECK( data.allocator.find( base )->live );
                    }
                    else if ( arm.result.value().numeral_u64() == 0 )
                    {
                        ++nulls;
                        SYMSALA_CHECK( data.allocator.find( base )->live );
                    }
                    else
                    {
                        SYMSALA_CHECK( !capacity );
                        SYMSALA_CHECK( !data.allocator.find( base )->live );

                        const auto address = *arm.result.value().numeral_u64();
                        SYMSALA_CHECK_EQUAL( data.allocator.find( address )->size, 8u );
                        SYMSALA_CHECK( data.storage.read( address + 4 ).initialized.is_false() );
                        SYMSALA_CHECK_EQUAL( f.memory->load( *arm.state,
                            arm.result.value(), 4 ).numeral_u64(), 0x12345678u );

                        continue;
                    }

                    SYMSALA_CHECK_EQUAL( f.memory->load(
                        *arm.state, old, 4 ).numeral_u64(), 0x12345678u );
                }

                SYMSALA_CHECK_EQUAL( nulls, 1u );
            } );
        }

        subtest( prefix + "realloc_zero_frees_without_a_spurious_failure_choice", [ = ]
        {
            AllocationPolicyFixture f( bits );

            const auto old = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.extent( 4 ) } );
            const auto arms = f.resize( old, f.extent( 0 ) );
            SYMSALA_CHECK_EQUAL( arms.size(), 1u );
            SYMSALA_CHECK_EQUAL( arms[ 0 ].result.value().numeral_u64(), 0u );
            SYMSALA_CHECK( !mem::memory_data( arms[ 0 ].state->mem ).allocator
                .find( *old.numeral_u64() )->live );
        } );

        subtest( prefix + "realloc_null_uses_the_same_allocation_choice", [ = ]
        {
            AllocationPolicyFixture f( bits );
            const auto arms = f.resize( f.extent( 0 ), f.extent( 4 ) );
            SYMSALA_CHECK_EQUAL( arms.size(), 2u );

            unsigned nulls = 0;
            unsigned success = 0;
            for ( const auto &arm : arms )
            {
                SYMSALA_CHECK( arm.result.has_value() );
                if ( arm.result.value().numeral_u64() == 0 )
                    ++nulls;
                else
                    ++success;
            }

            SYMSALA_CHECK_EQUAL( nulls, 1u );
            SYMSALA_CHECK_EQUAL( success, 1u );
        } );

        subtest( prefix + "invalid_and_unsupported_reallocs_do_not_become_null", [ = ]
        {
            AllocationPolicyFixture f( bits );
            const auto invalid = f.resize( f.local( 0 ), f.extent( 4 ) );
            SYMSALA_CHECK_EQUAL( invalid.size(), 1u );
            SYMSALA_CHECK_EQUAL( invalid[ 0 ].result.error().fault().kind,
                mem::FaultKind::InvalidFree );

            const auto symbolic = f.ctx.fresh( "resize_size", f.ctx.bv_sort( bits ) );
            const auto unsupported = f.resize( f.extent( 0 ), symbolic );
            SYMSALA_CHECK_EQUAL( unsupported.size(), 1u );
            SYMSALA_CHECK_EQUAL( unsupported[ 0 ].result.error().incomplete().kind,
                mem::IncompleteKind::Unsupported );
        } );

        subtest( prefix + "malloc_instruction_writes_both_results_and_advances_once", [ = ]
        {
            AllocationFixture f( bits );
            f.config.alloc_failure = AllocFail::MayFail;
            const auto main = f.function( "main", { ptr } );
            const auto saved = f.global( ptr );
            const auto size = f.constant( 4, ptr );

            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
            f.emit( main, 0, Opcode::COPY, "sl", { saved, 0 } );
            f.emit( main, 0, Opcode::FREE, "l", { 0 } );
            f.emit( main, 0, Opcode::RET );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );

            unsigned nulls = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                SYMSALA_CHECK_EQUAL( state.status(), exec::State::Status::Completed );
                if ( f.pointer_value( state, state.statics[ saved ] ) == 0 )
                    ++nulls;
            }

            SYMSALA_CHECK_EQUAL( nulls, 1u );
        } );

        subtest( prefix + "malloc_capacity_is_incomplete_even_with_a_completed_null_path", [ = ]
        {
            AllocationFixture f( bits );
            f.config.alloc_failure = AllocFail::MayFail;
            const auto main = f.function( "main", { ptr } );
            const auto size = f.constant( max, ptr );
            const auto sentinel = f.constant( 42, ptr );
            f.emit( main, 0, Opcode::COPY, "lc", { 0, sentinel } );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
            f.emit( main, 0, Opcode::RET );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );

            unsigned incomplete = 0;
            unsigned completed = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                if ( state.status() == exec::State::Status::Completed )
                    ++completed;
                else
                {
                    ++incomplete;
                    SYMSALA_CHECK_EQUAL( state.terminal->error.incomplete().kind,
                        mem::IncompleteKind::ResourceLimit );
                    SYMSALA_CHECK_EQUAL( state.frame().loc.instr, 1u );
                    SYMSALA_CHECK_EQUAL( f.pointer_value( state,
                        state.frame().locals[ 0 ] ), 42u );
                }
            }

            SYMSALA_CHECK_EQUAL( incomplete, 1u );
            SYMSALA_CHECK_EQUAL( completed, 1u );
        } );

        subtest( prefix + "stack_and_bootstrap_allocations_do_not_use_heap_failure_policy", [ = ]
        {
            AllocationFixture f( bits );
            f.config.alloc_failure = AllocFail::MayFail;
            const auto main = f.function( "main", { ptr } );
            const auto one = f.constant( 1, 1 );
            f.global( 4 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
            f.emit( main, 0, Opcode::RET );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );
        } );

        subtest( prefix + "configuration_rejects_unreplayable_test_generation", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::RET );
            f.config.output.enabled = true;
            f.config.output.generate_tests = true;
            f.config.output.source = "task.c";
            f.config.output.data_bits = bits;
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
            f.config.alloc_failure = AllocFail::MayFail;
            SYMSALA_CHECK_THROWS_AS( verify_config(
                f.config, Program( f.program ) ), exc::Unsupported );
            f.config.alloc_failure = static_cast< AllocFail >( 99 );
            SYMSALA_CHECK_THROWS_AS( verify_config( f.config,
                Program( f.program ) ), exc::Unsupported );
        } );
    }
}

} // namespace sala::sym::test
