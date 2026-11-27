#include "framework.hpp"
#include "fixture/allocation.hpp"

#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( malloc_instruction )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';
        const auto ptr = bits / 8;
        const auto max = bits == 32 ? u64( std::numeric_limits< u32 >::max() )
            : std::numeric_limits< u64 >::max();

        subtest( prefix + "allocate_store_load_and_free", [ = ]
        {
            AllocationFixture f( bits );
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
                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                f.completed();
                const auto address = f.pointer_value( f.state(), f.state().statics[ saved ] );
                SYMSALA_CHECK( address != 0 );
                const auto *object = mem::memory_data( f.state().mem ).allocator.find( address );
                SYMSALA_CHECK( object );
                SYMSALA_CHECK_EQUAL( object->duration, mem::StorageDuration::Heap );
                SYMSALA_CHECK_EQUAL( object->size, 4u );
                SYMSALA_CHECK( !object->live );
                SYMSALA_CHECK( !object->scope );
            }
        } );

        subtest( prefix + "new_heap_bytes_are_uninitialized", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, 4 } );
            const auto size = f.constant( 4, ptr );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
            f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
            const auto address = f.pointer_value( f.state(), f.state().frame().locals[ 0 ] );
            const auto *object = mem::memory_data( f.state().mem ).allocator.find( address );
            SYMSALA_CHECK( object && object->live );
        } );

        subtest( prefix + "free_retires_the_returned_heap_object", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, 4 } );
            const auto size = f.constant( 4, ptr );
            const auto value = f.constant( 7, 4 );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
            f.emit( main, 0, Opcode::STORE, "lc", { 0, value } );
            f.emit( main, 0, Opcode::FREE, "l", { 0 } );
            f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::UseAfterLifetime );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 3u );
        } );

        subtest( prefix + "zero_size_uses_existing_unique_freeable_object_semantics", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr, 1 } );
            const auto zero = f.constant( 0, ptr );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, zero } );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 1, zero } );
            f.emit( main, 0, Opcode::UNEQUAL, "lll", { 2, 0, 1 }, "u" );
            const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 1, 1 );
            f.emit( main, good, Opcode::FREE, "l", { 0 } );
            f.emit( main, good, Opcode::FREE, "l", { 1 } );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );

        subtest( prefix + "heap_allocation_survives_return_from_its_creator", [ = ]
        {
            AllocationFixture f( bits );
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

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );

        subtest( prefix + "capacity_failure_does_not_write_null_or_advance", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr } );
            const auto sentinel = f.constant( 42, ptr );
            const auto huge = f.constant( max, ptr );
            f.emit( main, 0, Opcode::COPY, "lc", { 0, sentinel } );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, huge } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete( mem::IncompleteKind::ResourceLimit );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 1u );
            SYMSALA_CHECK_EQUAL( f.pointer_value( f.state(),
                f.state().frame().locals[ 0 ] ), 42u );
        } );

        subtest( prefix + "symbolic_capacity_keeps_success_and_resource_failure", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, 4, ptr, ptr } );
            const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
            f.program.function_ref( nondet ).set_external( true );
            f.global( max - 256 );
            const auto sentinel = f.constant( 42, ptr );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 1 } );
            f.emit( main, 0, Opcode::CALL, "fl", { nondet, 0 } );
            f.emit( main, 0, Opcode::I2P, "ll", { 2, 1 } );
            f.emit( main, 0, Opcode::COPY, "lc", { 3, sentinel } );
            f.emit( main, 0, Opcode::MALLOC, "ll", { 3, 2 } );
            f.emit( main, 0, Opcode::FREE, "l", { 3 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );

            unsigned completed = 0;
            unsigned incomplete = 0;

            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                if ( state.status() == exec::State::Status::Completed )
                {
                    ++completed;
                    auto &alloc = mem::memory_data( state.mem ).allocator;
                    SYMSALA_CHECK( alloc.is_symbolic() );
                }
                else
                {
                    ++incomplete;
                    SYMSALA_CHECK_EQUAL( state.status(), exec::State::Status::Incomplete );
                    const auto &error = std::get< mem::Incomplete >( state.terminal->error );
                    SYMSALA_CHECK_EQUAL( error.kind, mem::IncompleteKind::ResourceLimit );
                    SYMSALA_CHECK_EQUAL( state.terminal->location->instr, 4u );
                    SYMSALA_CHECK_EQUAL( state.frame().loc.instr, 4u );
                    SYMSALA_CHECK_EQUAL( f.pointer_value( state, state.frame().locals[ 3 ] ), 42u );
                    SYMSALA_CHECK( mem::memory_data( state.mem ).allocator.is_concrete() );
                }
            }

            SYMSALA_CHECK_EQUAL( completed, 1u );
            SYMSALA_CHECK_EQUAL( incomplete, 1u );
        } );

        subtest( prefix + "uninitialized_size_faults_before_allocation", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr } );
            f.emit( main, 0, Opcode::MALLOC, "ll", { 0, 1 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
        } );

        subtest( prefix + "malformed_operand_widths_are_not_narrowed", [ = ]
        {
            for ( const auto wrong_destination : { false, true } )
            {
                AllocationFixture f( bits );
                const auto main = f.function( "main", { wrong_destination ? 2u : ptr } );
                const auto size = f.constant( 4, wrong_destination ? ptr : 2u );
                f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
                f.emit( main, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
                f.incomplete();
                SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 0u );
            }
        } );
    }
}

} // namespace sala::sym::test
