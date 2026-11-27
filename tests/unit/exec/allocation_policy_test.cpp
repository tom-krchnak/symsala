#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/allocation.hpp"
#include "fixture/allocation_policy.hpp"

#include <limits>

namespace sala::sym::test
{

SYMSALA_TEST( allocation_failure_policy )
{
    SYMSALA_CHECK_EQUAL( {
        .actual = ExecConfig{}.alloc_failure,
        .expected = AllocFail::Never,
    } );
}

SYMSALA_TEST( allocation_failure_policy_heap_success_and_null )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto size : { 0u, 4u } )
        {
            subtest( "heap_success_and_null_" + std::to_string( size ), [ = ]
            {
                AllocationPolicyFixture f( bits );

                f.set_local( 1, 17 );
                const auto before = f.allocator( f.state->mem ).size();
                auto arms = f.heap( *f.state, f.extent( size ) );

                SYMSALA_CHECK_EQUAL( {
                    .actual = arms.size(),
                    .expected = 2u,
                } );

                unsigned success = 0;
                unsigned failed = 0;
                for ( auto &arm : arms )
                {
                    SYMSALA_CHECK( arm.result.has_value() );
                    SYMSALA_CHECK( f.feasible( *arm.state ) );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.memory->load( *arm.state,
                            arm.state->frame().locals[ 1 ], 4 ).numeral_u64(),
                        .expected = 17u,
                    } );

                    const auto address = *arm.result.value().numeral_u64();
                    const auto &allocator = f.allocator( arm.state->mem );

                    if ( address == 0 )
                    {
                        ++failed;
                        SYMSALA_CHECK_EQUAL( {
                            .actual = allocator.size(),
                            .expected = before,
                        } );
                    }
                    else
                    {
                        ++success;
                        SYMSALA_CHECK_EQUAL( {
                            .actual = allocator.size(),
                            .expected = before + 1,
                        } );
                        SYMSALA_CHECK_EQUAL( {
                            .actual = allocator.find( address )->size,
                            .expected = size,
                        } );
                        SYMSALA_CHECK_EQUAL( {
                            .actual = allocator.find( address )->duration,
                            .expected = mem::StorageDuration::Heap,
                        } );
                    }

                    SYMSALA_CHECK( arm.state->inputs.empty() );
                }

                SYMSALA_CHECK_EQUAL( {
                    .actual = success,
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = failed,
                    .expected = 1u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( allocation_failure_policy_never_fail_does_not_create_a_choice )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits, AllocFail::Never );

        const auto arms = f.heap( *f.state, f.extent( 4 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( arms[ 0 ].result.has_value() );
        SYMSALA_CHECK( *arms[ 0 ].result.value().numeral_u64() != 0 );
        SYMSALA_CHECK( f.state->path_cond.constraints().empty() );
    } );
}

SYMSALA_TEST( allocation_failure_policy_zero_initialization_is_only_installed_on_success )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        const auto before = f.allocator( f.state->mem ).size();
        auto arms = f.heap( *f.state, f.extent( 4 ), mem::InitialContents::Zero );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );

        for ( auto &arm : arms )
        {
            SYMSALA_CHECK( arm.result.has_value() );

            const auto address = *arm.result.value().numeral_u64();
            if ( address != 0 )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.memory->load( *arm.state,
                        arm.result.value(), 4 ).numeral_u64(),
                    .expected = 0u,
                } );
            }
            else
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.allocator( arm.state->mem ).size(),
                    .expected = before,
                } );
            }
        }
    } );
}

SYMSALA_TEST( allocation_failure_policy_null_does_not_hide_capacity_incompleteness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        const auto max = f.config.layout.max();

        const auto before = f.allocator( f.state->mem ).size();
        const auto arms = f.heap( *f.state, f.extent( max ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );

        unsigned nulls = 0;
        unsigned incomplete = 0;
        for ( const auto &arm : arms )
        {
            SYMSALA_CHECK( f.feasible( *arm.state ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.allocator( arm.state->mem ).size(),
                .expected = before,
            } );

            if ( arm.result.has_value() )
            {
                ++nulls;
                SYMSALA_CHECK_EQUAL( {
                    .actual = arm.result.value().numeral_u64(),
                    .expected = 0u,
                } );
            }
            else
            {
                ++incomplete;
                SYMSALA_CHECK_EQUAL( {
                    .actual = arm.result.error().incomplete().kind,
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = nulls,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = incomplete,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = arms[ 0 ].guard,
            .expected = !arms[ 1 ].guard,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_symbolic_size_keeps_three_distinct_outcomes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        const auto size = f.ctx.fresh( "allocation_size", f.ctx.bv_sort( bits ) );
        const auto arms = f.heap( *f.state, size );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 3u,
        } );

        unsigned success = 0;
        unsigned nulls = 0;
        unsigned incomplete = 0;
        for ( const auto &arm : arms )
        {
            SYMSALA_CHECK( f.feasible( *arm.state ) );
            const auto &allocator = f.allocator( arm.state->mem );

            if ( !arm.result.has_value() )
            {
                ++incomplete;
                SYMSALA_CHECK_EQUAL( {
                    .actual = arm.result.error().incomplete().kind,
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );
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

        SYMSALA_CHECK_EQUAL( {
            .actual = success,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = nulls,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = incomplete,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_independent_allocations_have_all_four_choice_combinations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        auto first = f.heap( *f.state, f.extent( 4 ) );

        unsigned combinations = 0;
        for ( auto &arm : first )
        {
            const bool a = arm.result.value().numeral_u64() != 0;
            auto second = f.heap( *arm.state, f.extent( 4 ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = second.size(),
                .expected = 2u,
            } );

            for ( const auto &next : second )
            {
                SYMSALA_CHECK( f.feasible( *next.state ) );
                const bool b = next.result.value().numeral_u64() != 0;
                combinations |= 1u << ( unsigned( a ) * 2 + unsigned( b ) );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = combinations,
            .expected = 15u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 4u,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_failed_realloc_preserves_old_object )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto capacity : { false, true } )
        {
            const auto name = capacity
                ? "realloc_capacity_preserves_old_object"
                : "realloc_null_preserves_old_object";

            subtest( name, [ = ]
            {
                AllocationPolicyFixture f( bits );

                const auto max = f.config.layout.max();

                const auto old = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.extent( 4 ) } );
                f.memory->store( *f.state, old, 4, f.ctx.bv_val( 0x12345678, 32 ) );
                const auto base = *old.numeral_u64();
                auto arms = f.resize( old, f.extent( capacity
                    ? max
                    : 8 ) );

                SYMSALA_CHECK_EQUAL( {
                    .actual = arms.size(),
                    .expected = 2u,
                } );

                unsigned nulls = 0;
                for ( auto &arm : arms )
                {
                    SYMSALA_CHECK( f.feasible( *arm.state ) );
                    const auto &data = mem::memory_data( arm.state->mem );

                    if ( !arm.result.has_value() )
                    {
                        SYMSALA_CHECK( capacity );
                        SYMSALA_CHECK_EQUAL( {
                            .actual = arm.result.error().incomplete().kind,
                            .expected = mem::IncompleteKind::ResourceLimit,
                        } );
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

                        SYMSALA_CHECK_EQUAL( {
                            .actual = data.allocator.find( address )->size,
                            .expected = 8u,
                        } );
                        SYMSALA_CHECK( data.storage.read( address + 4 ).initialized.is_false() );
                        SYMSALA_CHECK_EQUAL( {
                            .actual = f.memory->load( *arm.state,
                                arm.result.value(), 4 ).numeral_u64(),
                            .expected = 0x12345678u,
                        } );

                        continue;
                    }

                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.memory->load(
                            *arm.state, old, 4 ).numeral_u64(),
                        .expected = 0x12345678u,
                    } );
                }

                SYMSALA_CHECK_EQUAL( {
                    .actual = nulls,
                    .expected = 1u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( allocation_failure_policy_realloc_zero_frees_without_a_spurious_failure_choice )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        const auto old = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.extent( 4 ) } );
        const auto arms = f.resize( old, f.extent( 0 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ 0 ].result.value().numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK( !f.allocator( arms[ 0 ].state->mem )
            .find( *old.numeral_u64() )->live );
    } );
}

SYMSALA_TEST( allocation_failure_policy_realloc_null_uses_the_same_allocation_choice )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        const auto arms = f.resize( f.extent( 0 ), f.extent( 4 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );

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

        SYMSALA_CHECK_EQUAL( {
            .actual = nulls,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = success,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_invalid_and_unsupported_reallocs_do_not_become_null )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationPolicyFixture f( bits );

        const auto invalid = f.resize( f.local( 0 ), f.extent( 4 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = invalid.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = invalid[ 0 ].result.error().fault().kind,
            .expected = mem::FaultKind::InvalidFree,
        } );

        const auto symbolic = f.ctx.fresh( "resize_size", f.ctx.bv_sort( bits ) );
        const auto unsupported = f.resize( f.extent( 0 ), symbolic );

        SYMSALA_CHECK_EQUAL( {
            .actual = unsupported.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = unsupported[ 0 ].result.error().incomplete().kind,
            .expected = mem::IncompleteKind::Unsupported,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_malloc_instruction_writes_both_results_and_advances_once )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        f.config.alloc_failure = AllocFail::MayFail;
        const auto main = f.function( "main", { ptr } );
        const auto saved = f.global( ptr );
        const auto size = f.constant( 4, ptr );

        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( main, 0, Opcode::COPY, "sl", { saved, 0 } );
        f.emit( main, 0, Opcode::FREE, "l", { 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );

        unsigned nulls = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );

            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            if ( f.static_pointer( state, saved ) == 0 )
                ++nulls;
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = nulls,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_malloc_capacity_is_incomplete_even_with_a_completed_null_path )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto max = f.config.layout.max();

        f.config.alloc_failure = AllocFail::MayFail;
        const auto main = f.function( "main", { ptr } );
        const auto size = f.constant( max, ptr );
        const auto sentinel = f.constant( 42, ptr );

        f.emit( main, 0, Opcode::COPY, "lc", { 0, sentinel } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );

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
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->error.incomplete().kind,
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().loc.instr,
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.local_pointer( state, 0 ),
                    .expected = 42u,
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = incomplete,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_stack_and_bootstrap_allocations_do_not_use_heap_failure_policy )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        f.config.alloc_failure = AllocFail::MayFail;
        const auto main = f.function( "main", { ptr } );
        const auto one = f.constant( 1, 1 );

        f.global( 4 );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( allocation_failure_policy_configuration_rejects_unreplayable_test_generation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );

        f.config.output.enabled = true;
        f.config.output.generate_tests = true;
        f.config.output.source = "task.c";
        f.config.output.data_bits = bits;
        f.cover_error_call();
        f.config.alloc_failure = AllocFail::MayFail;

        SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
            verify_config( f.config, Program( f.program ) ) );

        f.config.alloc_failure = static_cast< AllocFail >( 99 );

        SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
            verify_config( f.config, Program( f.program ) ) );
    } );
}

} // namespace sala::sym::test
