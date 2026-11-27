#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/allocation.hpp"
#include "utils/string.hpp"

#include <limits>

namespace sala::sym::test
{

SYMSALA_TEST( alloca_instruction_mixed_width_product_and_access_at_the_end )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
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
            const auto run_result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = run_result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();

            const auto address = f.static_pointer( f.state(), saved );
            const auto *object = f.allocator( f.state() ).find( address );
            SYMSALA_CHECK( object );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->duration,
                .expected = mem::StorageDuration::Stack,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->size,
                .expected = 12u,
            } );
            SYMSALA_CHECK( object->scope );
            SYMSALA_CHECK( !object->live );
        }
    } );
}

SYMSALA_TEST( alloca_instruction_zero_products_are_distinct_frame_owned_objects )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 1 } );
        const auto zero = f.constant( 0, 1 );
        const auto wide = f.constant( std::numeric_limits< u64 >::max(), 8 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, zero, wide } );
        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 1, wide, zero } );
        f.emit( main, 0, Opcode::UNEQUAL, "lll", { 2, 0, 1 }, "u" );
        const auto good = f.expect_equal( main, 0, { 2, Descriptor::LOCAL }, 1, 1 );
        f.emit( main, good, Opcode::HALT );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().status(),
            .expected = exec::State::Status::Error,
        } );
        f.failure< exec::ProgramError >();
        const auto &frame = f.state().frame();

        SYMSALA_CHECK_EQUAL( {
            .actual = frame.dynamic_scopes.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( frame.dynamic_scopes[ 0 ] != frame.dynamic_scopes[ 1 ] );

        for ( u32 i = 0; i < 2; ++i )
        {
            SYMSALA_CHECK( frame.dynamic_scopes[ i ] != frame.scope );
            const auto address = f.local_pointer( f.state(), i );
            const auto *object = f.allocator( f.state() ).find( address );

            SYMSALA_CHECK( object && object->live );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->size,
                .expected = 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->scope,
                .expected = frame.dynamic_scopes[ i ],
            } );
        }
    } );
}

SYMSALA_TEST( alloca_instruction_stack_bytes_start_uninitialized )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, 4 } );
        const auto one = f.constant( 1, 1 );
        const auto four = f.constant( 4, 1 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, four } );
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
            .actual = f.state().frame().dynamic_scopes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( alloca_instruction_stack_objects_cannot_be_freed )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto one = f.constant( 1, 1 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
        f.emit( main, 0, Opcode::FREE, "l", { 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::InvalidFree,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( alloca_instruction_product_overflow )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto ptr = test::pointer_bytes( bits );

        for ( const auto overflow : { false, true } )
        {
            subtest( ( overflow
                ? "product_overflow"
                : "capacity_failure" ), [ = ]
            {
                AllocationFixture f( bits );

                const auto max = f.config.layout.max();

                const auto main = f.function( "main", { ptr } );
                const auto count = f.constant( overflow
                    ? ( u64( 1 ) << ( bits - 1 ) )
                    : 1, ptr );
                const auto element = f.constant( overflow
                    ? 2
                    : max, ptr );
                const auto sentinel = f.constant( 42, ptr );

                f.emit( main, 0, Opcode::COPY, "lc", { 0, sentinel } );
                f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, count, element } );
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
                SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.local_pointer( f.state(), 0 ),
                    .expected = 42u,
                } );

                const auto &reason = f.failure< mem::Incomplete >().reason;

                SYMSALA_CHECK_EQUAL( {
                    .actual = util::contains( reason, "pointer width" ),
                    .expected = overflow,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.allocator( f.state() ).size(),
                    .expected = 4u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( alloca_instruction_full_128_bit_product_does_not_wrap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto huge = f.constant( std::numeric_limits< u64 >::max(), 8 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, huge, huge } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK( util::contains( f.failure< mem::Incomplete >().reason,
            "pointer width" ) );
    } );
}

SYMSALA_TEST( alloca_instruction_return_retires_only_the_callees_dynamic_objects )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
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

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frames.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().dynamic_scopes.size(),
            .expected = 1u,
        } );

        const auto &allocator = f.allocator( f.state() );
        const auto caller = f.local_pointer( f.state(), 0 );
        const auto escaped = f.local_pointer( f.state(), 2 );

        SYMSALA_CHECK( allocator.find( caller )->live );
        SYMSALA_CHECK( !allocator.find( escaped )->live );
        SYMSALA_CHECK( allocator.find( caller )->scope
            != allocator.find( escaped )->scope );
    } );
}

SYMSALA_TEST( alloca_instruction_frame_retirement_is_isolated_between_forks )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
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
            const auto address = f.static_pointer( state, saved );
            const auto *object = f.allocator( state ).find( address );

            SYMSALA_CHECK( object && object->scope );

            if ( state.status() == exec::State::Status::Completed )
            {
                ++retired;
                SYMSALA_CHECK( !object->live );
            }
            else
            {
                ++live;
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Error,
                } );
                SYMSALA_CHECK( object->live );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().dynamic_scopes.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().dynamic_scopes[ 0 ],
                    .expected = *object->scope,
                } );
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

SYMSALA_TEST( alloca_instruction_symbolic_product_separates_overflow_capacity_and_success )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto max = f.config.layout.max();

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

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 3u,
        } );

        unsigned success = 0;
        unsigned overflow = 0;
        unsigned capacity = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            if ( state.status() == exec::State::Status::Error )
            {
                ++success;
                SYMSALA_CHECK( state.terminal->error.is_program_error() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.frame().dynamic_scopes.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->location->instr,
                    .expected = 5u,
                } );
                SYMSALA_CHECK( f.allocator( state ).is_symbolic() );
            }
            else
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Incomplete,
                } );

                const auto &error = state.terminal->error.incomplete();

                SYMSALA_CHECK_EQUAL( {
                    .actual = error.kind,
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );

                if ( util::contains( error.reason, "pointer width" ) )
                    ++overflow;
                else
                    ++capacity;

                SYMSALA_CHECK_EQUAL( {
                    .actual = state.terminal->location->instr,
                    .expected = 4u,
                } );
                SYMSALA_CHECK( state.frame().dynamic_scopes.empty() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.local_pointer( state, 3 ),
                    .expected = 42u,
                } );
                SYMSALA_CHECK( f.allocator( state ).is_concrete() );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = success,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = overflow,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = capacity,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( alloca_instruction_repeated_symbolic_allocations_are_retired_on_return )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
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

        const auto &allocator = f.allocator( f.state() );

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

        SYMSALA_CHECK_EQUAL( {
            .actual = dynamic,
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( alloca_instruction_path_constraints_prune_impossible_product_overflow )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto ptr = f.pointer_bytes();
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

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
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
            SYMSALA_CHECK( f.state( i ).frames.empty() );
        }
    } );
}

SYMSALA_TEST( alloca_instruction_rejects_uninitialized_operands )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto ptr = test::pointer_bytes( bits );

        for ( const auto count_fault : { false, true } )
        {
            const auto name = count_fault
                ? "uninitialized_count"
                : "uninitialized_element_size";

            subtest( name, [ = ]
            {
                AllocationFixture f( bits );

                const auto main = f.function( "main", { ptr, ptr } );
                const auto one = f.constant( 1, 1 );

                if ( count_fault )
                    f.emit( main, 0, Opcode::ALLOCA, "llc", { 0, 1, one } );
                else
                    f.emit( main, 0, Opcode::ALLOCA, "lcl", { 0, one, 1 } );
                f.emit( main, 0, Opcode::RET );

                const auto run_result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = run_result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_fault( {
                    .expected = mem::FaultKind::Uninitialized,
                } );
                SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().terminal->location->instr,
                    .expected = 0u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( alloca_instruction_destination_must_have_pointer_width )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocationFixture f( bits );

        const auto main = f.function( "main", { 2 } );
        const auto one = f.constant( 1, 1 );

        f.emit( main, 0, Opcode::ALLOCA, "lcc", { 0, one, one } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK( f.state().frame().dynamic_scopes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 0u,
        } );
    } );
}

} // namespace sala::sym::test
