#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory.hpp"
#include "eval/fixture/evaluator.hpp"

#include <array>
#include <initializer_list>
#include <utility>

namespace sala::sym::test
{

SYMSALA_TEST( deallocate_null_pointer_constructors_use_the_target_layout )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto &memory = f.memory;
        const auto null = memory.null_ptr();

        SYMSALA_CHECK( null.is_bv() );
        SYMSALA_CHECK_EQUAL( {
            .actual = null.width(),
            .expected = bits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = null.numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &null.ctx(),
            .expected = &f.ctx,
        } );

        const auto invalid_access_step = f.memory.load(
            f.memory.fork( f.state ), null, f.load_spec( 1 ) );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        EvaluatorFixture evaluator( {}, {}, bits );

        const auto &access = *evaluator.memory;
        const auto exec_null = access.null_ptr();

        SYMSALA_CHECK_EQUAL( {
            .actual = exec_null.width(),
            .expected = bits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = exec_null.numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &exec_null.ctx(),
            .expected = &evaluator.ctx,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_null_is_a_noop )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.deallocate( f.memory.null_ptr() );
        const auto address = f.allocate( 4 );
        f.store( address, f.ctx.bv_val( 42, 32 ) );

        f.deallocate( f.pointer( 0 ) );
        f.deallocate( address - address );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_retires_all_aliases )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        f.store( address, f.ctx.bv_val( 0x12345678, 32 ) );
        const auto alias = f.offset( address, 0 );
        const auto interior = f.offset( address, 3 );

        f.deallocate( alias );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto use_after_lifetime_step_2 = f.memory.load(
            std::move( f.state ), interior, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto use_after_lifetime_step_3 = f.memory.store(std::move( f.state ),
            address, f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_3,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), address );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( deallocate_invalid_free_does_not_change_live_allocations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        f.store( address, f.ctx.bv_val( 99, 32 ) );

        for ( const auto offset : { 1u, 3u, 4u } )
        {
            const auto invalid_free_step = f.memory.deallocate(
                std::move( f.state ), f.offset( address, offset ) );

            f.check_fault( {
                .step = invalid_free_step,
                .expected = mem::FaultKind::InvalidFree,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( address, 4 ).numeral_u64(),
                .expected = 99u,
            } );
        }

        const auto invalid_free_step_2 = f.memory.deallocate(
            std::move( f.state ), f.pointer( f.memory.layout().max() ) );

        f.check_fault( {
            .step = invalid_free_step_2,
            .expected = mem::FaultKind::InvalidFree,
        } );

        f.deallocate( address );
    } );
}

SYMSALA_TEST( deallocate_non_heap_allocations_cannot_be_freed )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        for ( const auto duration : { mem::StorageDuration::Global,
            mem::StorageDuration::Stack } )
        {
            const auto address = f.allocate( 4, duration );
            f.store( address, f.ctx.bv_val( 17, 32 ) );

            const auto invalid_free_step = f.memory.deallocate(
                std::move( f.state ), address );

            f.check_fault( {
                .step = invalid_free_step,
                .expected = mem::FaultKind::InvalidFree,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( address, 4 ).numeral_u64(),
                .expected = 17u,
            } );
        }
    } );
}

SYMSALA_TEST( deallocate_zero_size_heap_can_be_freed_once )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto empty = f.allocate( 0 );
        const auto next = f.allocate( 1 );

        f.deallocate( empty );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), empty );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( next, 1 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( deallocate_symbolic_and_malformed_free_addresses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto symbolic = f.symbolic_pointer( "free_address" );

        auto freed = f.memory.deallocate( f.memory.fork( f.state ), symbolic );

        SYMSALA_CHECK_EQUAL( {
            .actual = freed.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( freed[ 0 ].is_success() );

        const auto valid = ( symbolic == f.memory.null_ptr() )
            || ( symbolic == address );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = freed[ 0 ].guard,
            .expected = valid,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = freed[ 1 ].fault().kind,
            .expected = mem::FaultKind::InvalidFree,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = freed[ 1 ].guard,
            .expected = !valid,
        } );

        const auto unsupported_step = f.memory.deallocate(
            std::move( f.state ), f.ctx.bool_val( false ) );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_2 = f.memory.deallocate(
            std::move( f.state ), f.ctx.bv_val( 0, bits == 32 ? 64 : 32 ) );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        f.deallocate( address );
    } );
}

SYMSALA_TEST( deallocate_invalid_or_foreign_expressions_are_rejected )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto foreign = other.terms().bv_val( 0, bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.deallocate( std::move( f.state ), Expr{} ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.deallocate( std::move( f.state ), foreign ) );

        f.deallocate( f.pointer( 0 ) );
    } );
}

SYMSALA_TEST( deallocate_free_does_not_follow_pointer_contents )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto holder = f.allocate( pointer_bytes( bits ) );
        const auto target = f.allocate( 4 );
        f.store( holder, target );
        f.store( target, f.ctx.bv_val( 123, 32 ) );

        f.deallocate( holder );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( target, 4 ).numeral_u64(),
            .expected = 123u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), holder, f.load_spec( pointer_bytes( bits ) ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_does_not_reuse_or_resurrect_addresses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        f.deallocate( old );
        const auto fresh = f.allocate( 4 );

        SYMSALA_CHECK( *fresh.numeral_u64() > *old.numeral_u64() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), old, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_freed_uninitialized_memory_reports_lifetime_fault )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        f.deallocate( address );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_requires_no_read_or_write_permission )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        mem::AllocRequest request{ .size = f.pointer( 4 ),
            .permissions = { .read = false, .write = false } };
        const auto address = MemoryFixture::accept( f.state,
            f.memory.allocate( std::move( f.state ), request ) ).base;

        f.deallocate( address );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_maximum_extent_does_not_walk_the_byte_range )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( f.memory.layout().max(),
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );
        f.store( last, f.ctx.bv_val( 0xab, 8 ) );

        f.deallocate( address );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), last, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), address );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_is_path_local )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        f.store( address, f.ctx.bv_val( 42, 32 ) );
        auto child = f.memory.fork( f.state );

        MemoryFixture::accept( child, f.memory.deallocate(
            std::move( child ), address ) );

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
        f.deallocate( address );

        const auto value = MemoryFixture::accept( live_copy,
            f.memory.load( std::move( live_copy ), address, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( deallocate_one_past_pointer_can_be_the_next_allocation_base )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto first = f.allocate( 4 );
        const auto second = f.allocate( 4 );
        f.store( first, f.ctx.bv_val( 11, 32 ) );
        const auto boundary = f.offset( first, 4 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = boundary,
            .expected = second,
        } );
        f.deallocate( boundary );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( first, 4 ).numeral_u64(),
            .expected = 11u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), second, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        f.deallocate( first );
    } );
}

SYMSALA_TEST( deallocate_alignment_padding_is_not_an_allocation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto first = f.allocate( 1 );
        mem::AllocRequest request{ .size = f.pointer( 4 ), .alignment = 16,
            .contents = mem::InitialContents::Zero };

        const auto aligned = MemoryFixture::accept( f.state,
            f.memory.allocate( std::move( f.state ), request ) ).base;

        SYMSALA_CHECK_EQUAL( {
            .actual = aligned.numeral_u64(),
            .expected = 16u,
        } );
        for ( const auto address : { 2u, 8u, 15u, 20u } )
        {
            f.check_fault( {
                .step = f.memory.deallocate(
                    std::move( f.state ), f.pointer( address ) ),
                .expected = mem::FaultKind::InvalidFree,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( first, 1 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( aligned, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        f.deallocate( aligned );
        f.deallocate( first );
    } );
}

SYMSALA_TEST( deallocate_zero_size_free_at_last_address_does_not_reset_the_cursor )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto large = f.allocate( f.memory.layout().max() - 1,
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        f.store( large, f.ctx.bv_val( 0x5a, 8 ) );
        const auto empty = f.allocate( 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = empty.numeral_u64(),
            .expected = f.memory.layout().max(),
        } );
        f.deallocate( empty );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), empty );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( large, 1 ).numeral_u64(),
            .expected = 0x5au,
        } );

        f.deallocate( large );

        const auto allocated = f.memory.allocate( std::move( f.state ),
            mem::AllocRequest{ .size = f.pointer( 1 ) } );

        SYMSALA_CHECK( !allocated.first.is_success() );
        SYMSALA_CHECK( allocated.first.guard.is_true() );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocated.first.incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
    } );
}

SYMSALA_TEST( deallocate_maximum_pointer_is_still_an_interior_pointer )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto base = f.allocate( f.memory.layout().max(),
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );
        f.store( last, f.ctx.bv_val( 0x7b, 8 ) );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), last );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( last, 1 ).numeral_u64(),
            .expected = 0x7bu,
        } );
        f.deallocate( base );
    } );
}

SYMSALA_TEST( deallocate_free_uses_pointer_width_arithmetic )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto max = f.pointer( f.memory.layout().max() );
        const auto wrapped_null = max + f.pointer( 1 );
        const auto wrapped_base = max + f.pointer( 2 );

        SYMSALA_CHECK_EQUAL( {
            .actual = address.numeral_u64(),
            .expected = 1u,
        } );
        f.deallocate( wrapped_null );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        f.deallocate( wrapped_base );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_conditional_free_preserves_both_lifetime_possibilities )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto condition = f.ctx.fresh( "choose_free", f.ctx.bool_sort() );
        const auto ambiguous = ite( condition, address, f.memory.null_ptr() );
        const auto same_base = ite( condition, address, address );

        auto freed = f.memory.deallocate( f.memory.fork( f.state ), ambiguous );

        SYMSALA_CHECK( freed[ 0 ].is_success() );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = freed[ 0 ].guard,
            .expected = f.ctx.bool_val( true ),
        } );

        auto loaded = f.memory.load( f.memory.fork(
            freed[ 0 ].state() ), address, f.load_spec( 4 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = loaded.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( loaded[ 0 ].is_success() );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = loaded[ 0 ].guard,
            .expected = !condition,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = loaded[ 1 ].fault().kind,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = loaded[ 1 ].guard,
            .expected = condition,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        f.deallocate( same_base );

        const auto invalid_free_step = f.memory.deallocate( std::move( f.state ),
            address );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_does_not_truncate_wrong_width_addresses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto wide_alias = f.ctx.bv_val( *address.numeral_u64(), bits + 8 );
        const auto narrow_alias = f.ctx.bv_val( *address.numeral_u64(), bits - 8 );

        const auto unsupported_step = f.memory.deallocate(
            std::move( f.state ), wide_alias );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_2 = f.memory.deallocate(
            std::move( f.state ), narrow_alias );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        f.deallocate( address );
    } );
}

SYMSALA_TEST( deallocate_disabled_access_does_not_resurrect_freed_memory )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        f.deallocate( address );
        auto store_spec = f.store_spec( 4 );
        store_spec.enable = f.ctx.bool_val( false );
        MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ), address,
            f.ctx.bv_val( 91, 32 ), store_spec ) );

        auto load_spec = f.load_spec( 4 );
        load_spec.enable = f.ctx.bool_val( false );
        load_spec.fallback = f.ctx.bv_val( 17, 32 );

        const auto fallback = MemoryFixture::accept( f.state,
            f.memory.load( std::move( f.state ), address, load_spec ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = fallback.numeral_u64(),
            .expected = 17u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), address );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( deallocate_forking_after_free_preserves_retirement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        f.deallocate( address );
        auto child = f.memory.fork( f.state );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( child ), address );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( child ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto request = mem::AllocRequest{ .size = f.pointer( 4 ) };
        const auto fresh = MemoryFixture::accept( child,
            f.memory.allocate( std::move( child ), request ) ).base;

        SYMSALA_CHECK( *fresh.numeral_u64() > *address.numeral_u64() );

        const auto invalid_free_step_2 = f.memory.deallocate(
            std::move( f.state ), fresh );

        f.check_fault( {
            .step = invalid_free_step_2,
            .expected = mem::FaultKind::InvalidFree,
        } );

        const auto use_after_lifetime_step_2 = f.memory.load(
            std::move( f.state ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_child_only_allocations_cannot_be_freed_in_parent )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto common = f.allocate( 4 );
        const auto request = mem::AllocRequest{ .size = f.pointer( 4 ) };

        auto child = f.memory.fork( f.state );
        const auto child_only = MemoryFixture::accept( child,
            f.memory.allocate( std::move( child ), request ) ).base;

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), child_only );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( common, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        MemoryFixture::accept( child, f.memory.deallocate(
            std::move( child ), child_only ) );
        const auto use_after_lifetime_step = f.memory.load(
            std::move( child ), child_only, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_does_not_clear_a_shared_page )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto first = f.allocate( 4 );
        const auto second = f.allocate( 4 );
        const auto symbolic = f.ctx.fresh( "neighbor", f.ctx.bv_sort( 32 ) );
        f.store( first, f.ctx.bv_val( 42, 32 ) );
        f.store( second, symbolic );
        auto child = f.memory.fork( f.state );

        MemoryFixture::accept( child, f.memory.deallocate(
            std::move( child ), first ) );

        const auto child_neighbor = MemoryFixture::accept( child,
            f.memory.load( std::move( child ), second, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = child_neighbor,
            .expected = symbolic,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( second, 4 ),
            .expected = symbolic,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( first, 4 ).numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( deallocate_heap_base_need_not_have_pointer_alignment )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.allocate( 1 );
        const auto address = f.allocate( 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = address.numeral_u64(),
            .expected = 2u,
        } );
        f.deallocate( address );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), address );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( deallocate_saved_pointer_value_outlives_its_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto holder = f.allocate( pointer_bytes( bits ) );
        const auto target = f.allocate( 4 );
        f.store( holder, target );
        const auto saved = f.load( holder, pointer_bytes( bits ) );
        f.deallocate( holder );

        f.deallocate( saved );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), target, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_instruction_applies_immediately )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        const auto address = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, address, 4, f.value( 42, 32 ) );
        f.set_local( 0, address );
        f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.memory->load( *f.state,
                f.local( 0 ), pointer_bytes( bits ) ),
            .expected = address,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, address, 4 ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->store( *f.state, address, 4, f.value( 1, 32 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.evaluator->step( *f.state ) );
    } );
}

SYMSALA_TEST( deallocate_free_null_instruction_is_a_noop )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        f.set_local( 0, 0 );
        f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

        for ( unsigned i = 0; i < 2; ++i )
        {
            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state->frame().loc.instr,
                .expected = 0u,
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.local( 0 ),
                pointer_bytes( bits ) ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_operand )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        constexpr std::array descriptors =
        {
            std::pair{ "local", Descriptor::LOCAL },
            std::pair{ "parameter", Descriptor::PARAMETER },
            std::pair{ "static", Descriptor::STATIC },
        };
        for ( const auto &[ name, descriptor ] : descriptors )
        {
            subtest( std::string( "FREE_operand_" ) + name, [ = ]
            {
                EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

                f.add_storage( descriptor, { pointer_bytes( bits ) } );
                const auto target = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.value( 4, bits ) } );
                f.set_storage( descriptor, 0, *target.numeral_u64() );
                f.add( Opcode::FREE, { { 0, descriptor } } );

                const auto result = f.evaluator->step( *f.state );
                const auto source = descriptor == Descriptor::LOCAL
                    ? f.local( 0 )
                    : descriptor == Descriptor::PARAMETER
                        ? f.parameter( 0 )
                        : f.state->statics.at( 0 );

                SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
                SYMSALA_CHECK_EXPR( f.solvers, {
                    .actual = f.memory->load( *f.state, source,
                        pointer_bytes( bits ) ),
                    .expected = target,
                } );
                SYMSALA_CHECK_THROWS_AS( exc::Error,
                    f.memory->deallocate( *f.state, target ) );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state->frame().loc.instr,
                    .expected = 0u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( deallocate_free_null_constant_does_not_free_constant_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto zeros = bits == 32
            ? std::initializer_list< u8 >{ 0, 0, 0, 0 }
            : std::initializer_list< u8 >{ 0, 0, 0, 0, 0, 0, 0, 0 };
        EvaluatorFixture f( {}, { zeros }, bits );

        f.add( Opcode::FREE, { { 0, Descriptor::CONSTANT } } );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.state->constants.at( 0 ),
                pointer_bytes( bits ) ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( deallocate_free_non_heap_target_preserves_its_contents )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

        for ( const auto duration : { mem::StorageDuration::Global, mem::StorageDuration::Stack } )
        {
            mem::AllocRequest request
            {
                .size = f.value( 4, bits ),
                .duration = duration,
                .scope = 1
            };

            const auto target = f.memory->allocate( *f.state, request );
            f.memory->store( *f.state, target, 4, f.value( 67, 32 ) );
            f.set_local( 0, target );

            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.evaluator->step( *f.state ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.memory->load( *f.state, target, 4 ).numeral_u64(),
                .expected = 67u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state->frame().loc.instr,
                .expected = 0u,
            } );
        }
    } );
}

SYMSALA_TEST( deallocate_free_uninitialized_operand_can_be_retried )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        const auto target = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, target, 4, f.value( 38, 32 ) );
        f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.evaluator->step( *f.state ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, target, 4 ).numeral_u64(),
            .expected = 38u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );

        f.set_local( 0, target );
        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, target, 4 ) );
    } );
}

SYMSALA_TEST( deallocate_free_symbolic_operand_does_not_choose_a_branch )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        const auto target = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, target, 4, f.value( 73, 32 ) );
        const auto condition = f.ctx.fresh( "free_or_null", f.ctx.bool_sort() );
        const auto pointer = ite( condition, target, f.memory->null_ptr() );
        f.set_local( 0, pointer );
        f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );

        const auto access = f.allocator( f.state->mem )
            .symbolic().check_access( target, 4, mem::AccessKind::Read );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = access.valid,
            .expected = !condition,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.memory->load( *f.state, f.local( 0 ),
                pointer_bytes( bits ) ),
            .expected = pointer,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( deallocate_memoryaccess_failure_preserves_the_execution_state )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        const auto address = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, address, 4, f.value( 91, 32 ) );
        const auto interior = address + f.value( 1, bits );

        f.set_local( 0, interior );
        f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.evaluator->step( *f.state ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, address, 4 ).numeral_u64(),
            .expected = 91u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );

        f.set_local( 0, address );
        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
    } );
}

} // namespace sala::sym::test
