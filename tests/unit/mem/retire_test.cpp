#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory.hpp"
#include "eval/fixture/evaluator.hpp"
#include "mem/data.hpp"

#include <limits>

namespace sala::sym::test
{

SYMSALA_TEST( empty_or_unknown_scope )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.retire_scope( 0 );
        f.retire_scope( 1 );
        f.retire_scope( std::numeric_limits< mem::ScopeId >::max() );
        const auto address = f.allocate_stack( 4, 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        f.retire_scope( 99 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( whole_scope_retirement )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto first = f.allocate_stack( 4, 7 );
        const auto second = f.allocate_stack( 4, 7 );
        const auto last = f.allocate_stack( 300, 7 );
        f.store( first, f.ctx.bv_val( 17, 32 ) );
        f.store( f.offset( last, 299 ), f.ctx.bv_val( 0xab, 8 ) );

        f.retire_scope( 7 );

        const std::array address_cases = { first, second, last, f.offset( last, 299 ) };

        for_subtests( combinations( address_cases ),
            [ & ]( const auto &address )
        {
            const auto use_after_lifetime_step = f.memory.load(
                std::move( f.state ), address, f.load_spec( 1 ) );

            f.check_fault( {
                .step = use_after_lifetime_step,
                .expected = mem::FaultKind::UseAfterLifetime,
            } );

            const auto use_after_lifetime_step_2 = f.memory.store( std::move( f.state ),
                address, f.ctx.bv_val( 1, 8 ), f.store_spec( 1 ) );

            f.check_fault( {
                .step = use_after_lifetime_step_2,
                .expected = mem::FaultKind::UseAfterLifetime,
            } );
        } );
    } );
}

SYMSALA_TEST( interleaved_scopes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto first = f.allocate_stack( 4, 0 );
        const auto other = f.allocate_stack( 4, 1 );
        const auto last = f.allocate_stack( 4, 0 );
        const auto high_scope = std::numeric_limits< mem::ScopeId >::max();
        const auto high = f.allocate_stack( 4, high_scope );

        f.retire_scope( 0 );
        f.retire_scope( 0 );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), first, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto use_after_lifetime_step_2 = f.memory.load(
            std::move( f.state ), last, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( other, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( high, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        f.retire_scope( high_scope );

        const auto use_after_lifetime_step_3 = f.memory.load(
            std::move( f.state ), high, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_3,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( other, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( non_stack_objects )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto stack = f.allocate_stack( 4, 5 );

        const std::array duration_cases =
            {
                mem::StorageDuration::Heap,
                mem::StorageDuration::Global,
            };

        for_subtests( combinations( duration_cases ),
            [ & ]( const auto duration )
        {
            mem::AllocRequest request
            {
                .size = f.pointer( 4 ),
                .duration = duration,
                .scope = 5,
                .contents = mem::InitialContents::Zero
            };
            const auto address = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            f.retire_scope( 5 );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( address, 4 ).numeral_u64(),
                .expected = 0u,
            } );
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), stack, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( zero_size_objects )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto empty = f.allocate_stack( 0, 3 );
        const auto live = f.allocate_stack( 4, 4 );

        f.retire_scope( 3 );

        const auto &allocator = f.allocator( f.state );
        const auto *allocation = allocator.find( *empty.numeral_u64() );

        SYMSALA_CHECK( allocation );
        SYMSALA_CHECK( !allocation->live );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), empty );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( live, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( allocation_after_retirement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate_stack( 4, 2 );
        f.retire_scope( 2 );
        const auto fresh = f.allocate_stack( 4, 2 );

        SYMSALA_CHECK( *fresh.numeral_u64() > *old.numeral_u64() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), old, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        f.retire_scope( 2 );

        const auto use_after_lifetime_step_2 = f.memory.load(
            std::move( f.state ), fresh, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( fault_priority )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        mem::AllocRequest request{ .size = f.pointer( 4 ),
            .duration = mem::StorageDuration::Stack,
            .scope = 9, .permissions = { .read = false, .write = false } };
        const auto address = MemoryFixture::accept( f.state,
            f.memory.allocate( std::move( f.state ), request ) ).base;

        f.retire_scope( 9 );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto use_after_lifetime_step_2 = f.memory.store(
            std::move( f.state ), address, f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( maximum_extent )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate_stack( f.memory.layout().max(), 11,
            mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );
        f.store( last, f.ctx.bv_val( 0x73, 8 ) );

        f.retire_scope( 11 );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto use_after_lifetime_step_2 = f.memory.load(
            std::move( f.state ), last, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( path_isolation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate_stack( 4, 1 );
        f.store( address, f.ctx.bv_val( 42, 32 ) );
        auto child = f.memory.fork( f.state );
        child = f.memory.retire_scope( std::move( child ), 1 );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( child ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 42u,
        } );

        auto live_copy = f.memory.fork( f.state );
        f.retire_scope( 1 );

        const auto value = MemoryFixture::accept( live_copy,
            f.memory.load( std::move( live_copy ), address, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 42u,
        } );
        auto dead_copy = f.memory.fork( f.state );

        const auto use_after_lifetime_step_2 = f.memory.load(
            std::move( dead_copy ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( frame_slot_lifetimes )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.add_parameter( pointer_bytes( bits ) );
        f.set_local( 0, 17 );
        f.set_parameter( 0, 23 );
        const auto scope = f.state->frame().scope;
        const auto local = f.local( 0 );
        const auto parameter = f.parameter( 0 );
        const auto &allocator = f.allocator( f.state->mem );

        SYMSALA_CHECK( scope != 0 );
        const std::array address_cases = { local, parameter };

        for_subtests( combinations( address_cases ),
            [ & ]( const auto &address )
        {
            const auto *allocation = allocator.find( *address.numeral_u64() );

            SYMSALA_CHECK( allocation );
            SYMSALA_CHECK_EQUAL( {
                .actual = allocation->duration,
                .expected = mem::StorageDuration::Stack,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = allocation->scope,
                .expected = opt< mem::ScopeId >( scope ),
            } );
            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.memory->deallocate( *f.state, address ) );
        } );
    } );
}

SYMSALA_TEST( callee_return )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.set_local( 0, 29 );
        const auto caller_local = f.local( 0 );
        const auto caller_scope = f.state->frame().scope;
        const auto callee = f.add_function( { 4, 0 },
            { pointer_bytes( bits ), 0 } );

        f.enter( callee );
        f.set_local( 0, 37 );
        f.set_parameter( 0, *caller_local.numeral_u64() );

        const auto callee_scope = f.state->frame().scope;
        const auto callee_local = f.local( 0 );
        const auto callee_param = f.parameter( 0 );
        const auto empty_local = f.local( 1 );
        f.add( Opcode::RET );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Return >( result ) );
        SYMSALA_CHECK( caller_scope != callee_scope );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frames.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, callee_local, 4 ).numeral_u64(),
            .expected = 37u,
        } );

        f.leave();

        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frames.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().scope,
            .expected = caller_scope,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, caller_local, 4 ).numeral_u64(),
            .expected = 29u,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, callee_local, 4 ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, callee_param, pointer_bytes( bits ) ) );

        const auto &allocator = f.allocator( f.state->mem );
        const auto *empty = allocator.find( *empty_local.numeral_u64() );

        SYMSALA_CHECK( empty && !empty->live );

        f.enter( callee );

        SYMSALA_CHECK( f.state->frame().scope != caller_scope );
        SYMSALA_CHECK( f.state->frame().scope != callee_scope );
        f.set_local( 0, 51 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.local( 0 ), 4 ).numeral_u64(),
            .expected = 51u,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, callee_local, 4 ) );
    } );
}

SYMSALA_TEST( dynamic_frame_scopes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.set_local( 0, 17 );
        const auto caller = f.local( 0 );
        const auto callee = f.add_function( { 4 } );

        f.enter( callee );
        const auto local = f.local( 0 );
        const auto scope = f.state->new_scope();
        const auto dynamic = f.memory->allocate( *f.state,
            mem::AllocRequest
            {
                .size = f.value( 4, bits ),
                .duration = mem::StorageDuration::Stack,
                .scope = scope,
                .contents = mem::InitialContents::Zero
            } );

        f.state->frame().dynamic_scopes.push_back( scope );
        f.state->frame().dynamic_scopes.push_back( scope );
        const auto heap = f.memory->allocate( *f.state,
            mem::AllocRequest
            {
                .size = f.value( 4, bits ),
                .contents = mem::InitialContents::Zero
            } );

        f.memory->retire_frame( *f.state );
        f.memory->retire_frame( *f.state );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frames.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, local, 4 ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, dynamic, 4 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, caller, 4 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, heap, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( forked_return )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.set_local( 0, 11 );
        const auto caller = f.local( 0 );
        const auto callee = f.add_function( { 4 } );

        f.enter( callee );
        f.set_local( 0, 23 );
        const auto local = f.local( 0 );
        auto &parent = *f.state;
        auto &child = f.states.fork( parent );
        f.state = &child;

        f.leave();

        SYMSALA_CHECK_EQUAL( {
            .actual = child.frames.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = parent.frames.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( child, local, 4 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( parent, local, 4 ).numeral_u64(),
            .expected = 23u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( child, caller, 4 ).numeral_u64(),
            .expected = 11u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( parent, caller, 4 ).numeral_u64(),
            .expected = 11u,
        } );
    } );
}

SYMSALA_TEST( unassigned_frame_scope )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.set_local( 0, 19 );
        const auto local = f.local( 0 );
        const auto scope = f.state->frame().scope;
        f.state->frame().scope = 0;

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->retire_frame( *f.state ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, local, 4 ).numeral_u64(),
            .expected = 19u,
        } );

        f.state->frame().scope = scope;
        f.leave();

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, local, 4 ) );
    } );
}

SYMSALA_TEST( last_and_missing_frames )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        const auto local = f.local( 0 );
        f.leave();

        SYMSALA_CHECK( f.state->frames.empty() );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, local, 4 ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->retire_frame( *f.state ) );

        f.enter( 0 );
        f.set_local( 0, 41 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.local( 0 ), 4 ).numeral_u64(),
            .expected = 41u,
        } );
    } );
}

} // namespace sala::sym::test
