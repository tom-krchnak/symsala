#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/allocation.hpp"

#include <limits>

namespace sala::sym::test
{

SYMSALA_TEST( malloc_instruction_allocate_store_load_and_free )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4 } );
        const auto saved = f.global( ptr );
        const auto size = f.constant( 4, ptr );
        const auto value = f.constant( 42, 4 );

        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( main, 0, Opcode::COPY, "sl", { saved, 0 } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, value } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
        const auto good = f.expect_equal( main, 0, { 1, Descriptor::LOCAL }, 42, 4 );
        f.emit( main, good, Opcode::FREE, "l", { 0 } );
        f.emit( main, good, Opcode::RET );

        for ( unsigned run = 0; run < 2; ++run )
        {
            const auto run_result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = run_result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();

            const auto address = f.static_pointer( f.state(), saved );
            SYMSALA_CHECK( address != 0 );

            const auto *object = f.allocator( f.state() ).find( address );
            SYMSALA_CHECK( object );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->duration,
                .expected = mem::StorageDuration::Heap,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->size,
                .expected = 4u,
            } );
            SYMSALA_CHECK( !object->live );
            SYMSALA_CHECK( !object->scope );
        }
    } );
}

SYMSALA_TEST( malloc_instruction_new_heap_bytes_are_uninitialized )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4 } );
        const auto size = f.constant( 4, ptr );

        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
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
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );

        const auto address = f.local_pointer( f.state(), 0 );
        const auto *object = f.allocator( f.state() ).find( address );
        SYMSALA_CHECK( object && object->live );
    } );
}

SYMSALA_TEST( malloc_instruction_free_retires_the_returned_heap_object )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4 } );
        const auto size = f.constant( 4, ptr );
        const auto value = f.constant( 7, 4 );

        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, value } );
        f.emit( main, 0, Opcode::FREE, "l", { 0 } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 3u,
        } );
    } );
}

SYMSALA_TEST( malloc_instruction_zero_size_uses_existing_unique_freeable_object_semantics )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 1 } );
        const auto zero = f.constant( 0, ptr );

        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, zero } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 1, zero } );
        f.emit( main, 0, Opcode::UNEQUAL, "lll", { 2, 0, 1 }, "u" );
        const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 1, 1 );
        f.emit( main, good, Opcode::FREE, "l", { 0 } );
        f.emit( main, good, Opcode::FREE, "l", { 1 } );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
    } );
}

SYMSALA_TEST( malloc_instruction_heap_allocation_survives_return_from_its_creator )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 4 } );
        const auto factory = f.function( "factory", { ptr }, { ptr } );
        const auto size = f.constant( 4, ptr );
        const auto value = f.constant( 17, 4 );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { factory, 1 } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, value } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 2, 0 } );
        const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 17, 4 );
        f.emit( main, good, Opcode::FREE, "l", { 0 } );
        f.emit( main, good, Opcode::RET );
        f.emit( factory, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( factory, 0, Opcode::STORE, "pl", { 0, 0 } );
        f.emit( factory, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
    } );
}

SYMSALA_TEST( malloc_instruction_capacity_failure_does_not_write_null_or_advance )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto max = f.config.layout.max();
        const auto main = f.function( "main", { ptr } );
        const auto sentinel = f.constant( 42, ptr );
        const auto huge = f.constant( max, ptr );

        f.emit( main, 0, Opcode::COPY, "lc", { 0, sentinel } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, huge } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.local_pointer( f.state(), 0 ),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( malloc_instruction_symbolic_capacity_keeps_success_and_resource_failure )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto max = f.config.layout.max();
        const auto main = f.function( "main", { ptr, 4, ptr, ptr } );
        const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
        const auto sentinel = f.constant( 42, ptr );

        f.program.function_ref( nondet ).set_external( true );
        f.global( max - 256 );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 0 } );
        f.emit( main, 0, Opcode::I2P, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::COPY, "lc", { 3, sentinel } );
        f.emit( main, 0, Opcode::MALLOC, "ll", { 3, 2 } );
        f.emit( main, 0, Opcode::FREE, "l", { 3 } );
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

        unsigned completed = 0;
        unsigned incomplete = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            if ( state.status() == exec::State::Status::Completed )
            {
                ++completed;
                auto &alloc = f.allocator( state );

                SYMSALA_CHECK( alloc.is_symbolic() );
            }
            else
            {
                ++incomplete;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Incomplete,
                } );

                const auto &error = state.terminal->error.incomplete();

                SYMSALA_CHECK_EQUAL( {
                    .actual = error.kind,
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->location->instr,
                    .expected = 4u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().loc.instr,
                    .expected = 4u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.local_pointer( state, 3 ),
                    .expected = 42u,
                } );
                SYMSALA_CHECK( f.allocator( state ).is_concrete() );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = completed,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = incomplete,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( malloc_instruction_uninitialized_size_faults_before_allocation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        f.emit( main, 0, Opcode::MALLOC, "ll", { 0, 1 } );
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
            .actual = f.state().terminal->location->instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( malloc_instruction_malformed_operand_widths_are_not_narrowed )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto ptr = test::pointer_bytes( bits );

        for ( const auto wrong_destination : { false, true } )
        {
            AllocationFixture f( bits );

            const auto main = f.function( "main", { wrong_destination
                ? 2u
                : ptr } );
            const auto size = f.constant( 4, wrong_destination
                ? ptr
                : 2u );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
            f.emit( main, 0, Opcode::RET );

            const auto run_result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = run_result,
                .expected = exec::RunResult::Incomplete,
            } );
            f.check_incomplete( {
                .expected = mem::IncompleteKind::Unsupported,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state().frame().loc.instr,
                .expected = 0u,
            } );
        }
    } );
}

} // namespace sala::sym::test
