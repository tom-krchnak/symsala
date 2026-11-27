#include "framework.hpp"
#include "fixture/allocation.hpp"

#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( alloca_instruction )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';
        const auto ptr = bits / 8;
        const auto max = bits == 32 ? u64( std::numeric_limits< u32 >::max() )
            : std::numeric_limits< u64 >::max();

        subtest( prefix + "mixed_width_product_and_access_at_the_end", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr, 4 } );
            const auto count = f.constant( 3, 1 );
            const auto element = f.constant( 4, 2 );
            const auto two = f.constant( 2, ptr );
            const auto four = f.constant( 4, ptr );
            const auto value = f.constant( 17, 4 );
            const auto saved = f.global( ptr );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, count, element } );
            f.emit( main, 0, Opcode::COPY, "sl", { saved, 0 } );
            f.emit( main, 0, Opcode::MOVEPTR, "llcc", { 1, 0, two, four } );
            f.emit( main, 0, Opcode::STORE, "lc", { 1, value } );
            f.emit( main, 0, Opcode::LOAD, "ll", { 2, 1 } );
            const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 17, 4 );
            f.emit( main, good, Opcode::RET );

            for ( unsigned run = 0; run < 2; ++run )
            {
                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                f.completed();
                const auto address = f.pointer_value( f.state(), f.state().statics[ saved ] );
                const auto *object = mem::memory_data( f.state().mem ).allocator.find( address );
                SYMSALA_CHECK( object );
                SYMSALA_CHECK_EQUAL( object->duration, mem::StorageDuration::Stack );
                SYMSALA_CHECK_EQUAL( object->size, 12u );
                SYMSALA_CHECK( object->scope );
                SYMSALA_CHECK( !object->live );
            }
        } );

        subtest( prefix + "zero_products_are_distinct_frame_owned_objects", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr, 1 } );
            const auto zero = f.constant( 0, 1 );
            const auto wide = f.constant( std::numeric_limits< u64 >::max(), 8 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, zero, wide } );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, wide, zero } );
            f.emit( main, 0, Opcode::UNEQUAL, "lll", { 2, 0, 1 }, "u" );
            const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 1, 1 );
            f.emit( main, good, Opcode::HALT );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.state().status(), exec::State::Status::Error );
            f.failure< exec::ProgramError >();
            const auto &frame = f.state().frame();
            SYMSALA_CHECK_EQUAL( frame.dynamic_scopes.size(), 2u );
            SYMSALA_CHECK( frame.dynamic_scopes[ 0 ] != frame.dynamic_scopes[ 1 ] );
            for ( u32 i = 0; i < 2; ++i )
            {
                SYMSALA_CHECK( frame.dynamic_scopes[ i ] != frame.scope );
                const auto address = f.pointer_value( f.state(), frame.locals[ i ] );
                const auto *object = mem::memory_data( f.state().mem ).allocator.find( address );
                SYMSALA_CHECK( object && object->live );
                SYMSALA_CHECK_EQUAL( object->size, 0u );
                SYMSALA_CHECK_EQUAL( object->scope, frame.dynamic_scopes[ i ] );
            }
        } );

        subtest( prefix + "stack_bytes_start_uninitialized", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, 4 } );
            const auto one = f.constant( 1, 1 );
            const auto four = f.constant( 4, 1 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, four } );
            f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().frame().dynamic_scopes.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
        } );

        subtest( prefix + "stack_objects_cannot_be_freed", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr } );
            const auto one = f.constant( 1, 1 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
            f.emit( main, 0, Opcode::FREE, "l", { 0 } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::InvalidFree );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
        } );

        for ( const auto overflow : { false, true } )
        {
            subtest( prefix + ( overflow ? "product_overflow" : "capacity_failure" ), [ = ]
            {
                AllocationFixture f( bits );
                const auto main = f.function( "main", { ptr } );
                const auto count = f.constant( overflow ? ( u64( 1 ) << ( bits - 1 ) ) : 1, ptr );
                const auto element = f.constant( overflow ? 2 : max, ptr );
                const auto sentinel = f.constant( 42, ptr );
                f.emit( main, 0, Opcode::COPY, "lc", { 0, sentinel } );
                f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, count, element } );
                f.emit( main, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
                f.incomplete( mem::IncompleteKind::ResourceLimit );
                SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
                SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 1u );
                SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
                SYMSALA_CHECK_EQUAL( f.pointer_value(
                    f.state(), f.state().frame().locals[ 0 ] ), 42u );
                const auto &reason = f.failure< mem::Incomplete >().reason;
                SYMSALA_CHECK_EQUAL( reason.find( "pointer width" ) != std::string::npos, overflow );
                SYMSALA_CHECK_EQUAL( mem::memory_data( f.state().mem ).allocator.size(), 4u );
            } );
        }

        subtest( prefix + "full_128_bit_product_does_not_wrap", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr } );
            const auto huge = f.constant( std::numeric_limits< u64 >::max(), 8 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, huge, huge } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete( mem::IncompleteKind::ResourceLimit );
            SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
            SYMSALA_CHECK( f.failure< mem::Incomplete >().reason
                .find( "pointer width" ) != std::string::npos );
        } );

        subtest( prefix + "return_retires_only_the_callees_dynamic_objects", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, ptr, ptr, 4 } );
            const auto callee = f.function( "callee", { ptr }, { ptr, ptr } );
            const auto one = f.constant( 1, 1 );
            const auto four = f.constant( 4, 1 );
            const auto value = f.constant( 9, 4 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, four } );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 2 } );
            f.emit( main, 0, Opcode::CALL, "fll", { callee, 0, 1 } );
            f.emit( main, 0, Opcode::LOAD, "ll", { 3, 0 } );
            const auto good = f.expect_equal( main, 0, { 3, Descriptor::LOCAL }, 9, 4 );
            f.emit( main, good, Opcode::LOAD, "ll", { 3, 2 } );
            f.emit( main, good, Opcode::RET );

            f.emit( callee, 0, Opcode::ALLOCA, "lcc", { 0, one, four } );
            f.emit( callee, 0, Opcode::STORE, "pc", { 0, value } );
            f.emit( callee, 0, Opcode::STORE, "lc", { 0, value } );
            f.emit( callee, 0, Opcode::STORE, "pl", { 1, 0 } );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::UseAfterLifetime );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().frame().dynamic_scopes.size(), 1u );

            const auto &allocator = mem::memory_data( f.state().mem ).allocator;
            const auto caller = f.pointer_value( f.state(), f.state().frame().locals[ 0 ] );
            const auto escaped = f.pointer_value( f.state(), f.state().frame().locals[ 2 ] );
            SYMSALA_CHECK( allocator.find( caller )->live );
            SYMSALA_CHECK( !allocator.find( escaped )->live );
            SYMSALA_CHECK( allocator.find( caller )->scope
                != allocator.find( escaped )->scope );
        } );

        subtest( prefix + "frame_retirement_is_isolated_between_forks", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { ptr, 4, ptr } );
            const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
            f.program.function_ref( nondet ).set_external( true );
            const auto one = f.constant( 1, 1 );
            const auto saved = f.global( ptr );
            const auto completed = f.block( main );
            const auto stopped = f.block( main );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
            f.emit( main, 0, Opcode::COPY, "sl", { saved, 0 } );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 2, 1 } );
            f.emit( main, 0, Opcode::CALL, "fl", { nondet, 2 } );
            f.emit( main, 0, Opcode::BRANCH, "l", { 1 } );
            auto &branch = f.program.function_ref( main ).basic_block_ref( 0 );
            branch.push_back_successor( completed );
            branch.push_back_successor( stopped );
            f.emit( main, completed, Opcode::RET );
            f.emit( main, stopped, Opcode::HALT );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );

            unsigned retired = 0;
            unsigned live = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                const auto address = f.pointer_value( state, state.statics[ saved ] );
                const auto *object = mem::memory_data( state.mem ).allocator.find( address );
                SYMSALA_CHECK( object && object->scope );
                if ( state.status() == exec::State::Status::Completed )
                {
                    ++retired;
                    SYMSALA_CHECK( !object->live );
                }
                else
                {
                    ++live;
                    SYMSALA_CHECK_EQUAL( state.status(), exec::State::Status::Error );
                    SYMSALA_CHECK( object->live );
                    SYMSALA_CHECK_EQUAL( state.frame().dynamic_scopes.size(), 1u );
                    SYMSALA_CHECK_EQUAL( state.frame().dynamic_scopes[ 0 ], *object->scope );
                }
            }

            SYMSALA_CHECK_EQUAL( retired, 1u );
            SYMSALA_CHECK_EQUAL( live, 1u );
        } );

        subtest( prefix + "symbolic_product_separates_overflow_capacity_and_success", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { 4, ptr, 1, ptr } );
            const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
            f.program.function_ref( nondet ).set_external( true );
            const auto element = f.constant( max, ptr );
            const auto sentinel = f.constant( 42, ptr );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
            f.emit( main, 0, Opcode::TRUNCATE, "ll", { 2, 0 }, "u" );
            f.emit( main, 0, Opcode::COPY, "lc", { 3, sentinel } );
            f.emit( main, 0, Opcode::ALLOCA, "llc", { 3, 2, element } );
            f.emit( main, 0, Opcode::HALT );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 3u );

            unsigned success = 0;
            unsigned overflow = 0;
            unsigned capacity = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                if ( state.status() == exec::State::Status::Error )
                {
                    ++success;
                    SYMSALA_CHECK( std::holds_alternative<
                        exec::ProgramError >( state.terminal->error ) );
                    SYMSALA_CHECK_EQUAL( state.frame().dynamic_scopes.size(), 1u );
                    SYMSALA_CHECK_EQUAL( state.terminal->location->instr, 5u );
                    SYMSALA_CHECK( mem::memory_data( state.mem ).allocator.is_symbolic() );
                }
                else
                {
                    SYMSALA_CHECK_EQUAL( state.status(), exec::State::Status::Incomplete );
                    const auto &error = std::get< mem::Incomplete >( state.terminal->error );
                    SYMSALA_CHECK_EQUAL( error.kind, mem::IncompleteKind::ResourceLimit );

                    if ( error.reason.find( "pointer width" ) != std::string::npos )
                        ++overflow;
                    else
                        ++capacity;

                    SYMSALA_CHECK_EQUAL( state.terminal->location->instr, 4u );
                    SYMSALA_CHECK( state.frame().dynamic_scopes.empty() );
                    SYMSALA_CHECK_EQUAL( f.pointer_value(
                        state, state.frame().locals[ 3 ] ), 42u );
                    SYMSALA_CHECK( mem::memory_data( state.mem ).allocator.is_concrete() );
                }
            }

            SYMSALA_CHECK_EQUAL( success, 1u );
            SYMSALA_CHECK_EQUAL( overflow, 1u );
            SYMSALA_CHECK_EQUAL( capacity, 1u );
        } );

        subtest( prefix + "repeated_symbolic_allocations_are_retired_on_return", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { 4, ptr, ptr, ptr } );
            const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
            f.program.function_ref( nondet ).set_external( true );
            const auto mask = f.constant( 3, 4 );
            const auto one = f.constant( 1, 4 );
            const auto element = f.constant( 2, 2 );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
            f.emit( main, 0, Opcode::AND, "llc", { 0, 0, mask }, "u" );
            f.emit( main, 0, Opcode::ADD, "llc", { 0, 0, one }, "u" );
            f.emit( main, 0, Opcode::ALLOCA, "llc", { 2, 0, element } );
            f.emit( main, 0, Opcode::ALLOCA, "llc", { 3, 0, element } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );
            const auto &allocator = mem::memory_data( f.state().mem ).allocator;
            SYMSALA_CHECK( allocator.is_symbolic() );
            unsigned dynamic = 0;
            opt< mem::ScopeId > previous;
            for ( const auto &object : allocator.symbolic().allocations() )
            {
                if ( object.duration == mem::StorageDuration::Stack )
                    SYMSALA_CHECK( object.alive.is_false() );

                if ( !object.size.numeral_u64() )
                {
                    ++dynamic;
                    SYMSALA_CHECK( object.scope );
                    SYMSALA_CHECK( object.scope != previous );
                    previous = object.scope;
                }
            }
            SYMSALA_CHECK_EQUAL( dynamic, 2u );
        } );

        subtest( prefix + "path_constraints_prune_impossible_product_overflow", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { 4, ptr, 1, ptr } );
            const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { ptr } );
            f.program.function_ref( nondet ).set_external( true );
            const auto two = f.constant( 2, 4 );
            const auto element = f.constant( u64( 1 ) << ( bits - 1 ), ptr );
            const auto skip = f.block( main );
            const auto allocate = f.block( main );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
            f.emit( main, 0, Opcode::LESS, "llc", { 2, 0, two }, "u" );
            f.emit( main, 0, Opcode::BRANCH, "l", { 2 } );
            auto &branch = f.program.function_ref( main ).basic_block_ref( 0 );
            branch.push_back_successor( skip );
            branch.push_back_successor( allocate );
            f.emit( main, skip, Opcode::RET );
            f.emit( main, allocate, Opcode::ALLOCA, "llc", { 3, 0, element } );
            f.emit( main, allocate, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                SYMSALA_CHECK_EQUAL( f.state( i ).status(), exec::State::Status::Completed );
                SYMSALA_CHECK( f.state( i ).frames.empty() );
            }
        } );

        for ( const auto count_fault : { false, true } )
        {
            const auto name = count_fault
                ? "uninitialized_count"
                : "uninitialized_element_size";

            subtest( prefix + name, [ = ]
            {
                AllocationFixture f( bits );
                const auto main = f.function( "main", { ptr, ptr } );
                const auto one = f.constant( 1, 1 );
                if ( count_fault )
                    f.emit( main, 0, Opcode::ALLOCA, "llc", { 0, 1, one } );
                else
                    f.emit( main, 0, Opcode::ALLOCA, "lcl", { 0, one, 1 } );
                f.emit( main, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                f.fault( mem::FaultKind::Uninitialized );
                SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
                SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
            } );
        }

        subtest( prefix + "destination_must_have_pointer_width", [ = ]
        {
            AllocationFixture f( bits );
            const auto main = f.function( "main", { 2 } );
            const auto one = f.constant( 1, 1 );
            f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
        } );
    }
}

} // namespace sala::sym::test
