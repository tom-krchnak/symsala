#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory.hpp"
#include "fixture/symbolic_bulk.hpp"
#include "eval/fixture/evaluator.hpp"
#include "mem/data.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( reallocate_null_pointer_allocates_uninitialized_heap_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.reallocate( f.pointer( 0 ), 4 );
        const auto *allocation = f.allocator( f.state ).find(
            *address.numeral_u64() );

        SYMSALA_CHECK( allocation );
        SYMSALA_CHECK( allocation->live );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocation->duration,
            .expected = mem::StorageDuration::Heap,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocation->size,
            .expected = 4u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = address.width(),
            .expected = bits,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        f.store( address, f.ctx.bv_val( 42, 32 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 42u,
        } );

        f.deallocate( address );
    } );
}

SYMSALA_TEST( reallocate_null_pointer_and_zero_size_do_not_allocate )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto result = f.reallocate( f.pointer( 0 ), 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = result.numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.width(),
            .expected = bits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( f.state ).size(),
            .expected = 0u,
        } );

        const auto first = f.allocate( 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = first.numeral_u64(),
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( reallocate_growth_preserves_prefix_and_leaves_tail_uninitialized )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        f.store( old, f.ctx.bv_val( 0x12345678, 32 ) );
        const auto fresh = f.reallocate( old, 8 );

        SYMSALA_CHECK( *fresh.numeral_u64() > *old.numeral_u64() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), f.offset( fresh, 4 ),
            f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), old, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), old );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );

        f.store( f.offset( fresh, 4 ), f.ctx.bv_val( 7, 32 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( fresh, 4 ), 4 ).numeral_u64(),
            .expected = 7u,
        } );
    } );
}

SYMSALA_TEST( reallocate_shrink_copies_only_the_preserved_prefix )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 8 );
        const auto neighbor = f.allocate( 4 );
        f.store( old, f.ctx.bv_val( 0x8877665544332211ULL, 64 ) );
        f.store( neighbor, f.ctx.bv_val( 71, 32 ) );
        const auto fresh = f.reallocate( old, 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 0x44332211u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( neighbor, 4 ).numeral_u64(),
            .expected = 71u,
        } );

        const auto out_of_bounds_step = f.memory.load(
            std::move( f.state ), fresh, f.load_spec( 8 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), old, f.load_spec( 4 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( reallocate_same_size_still_creates_a_new_allocation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        f.store( old, f.ctx.bv_val( 17, 32 ) );
        const auto fresh = f.reallocate( old, 4 );

        SYMSALA_CHECK( fresh.numeral_u64() != old.numeral_u64() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( f.state ).size(),
            .expected = 2u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), old, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( reallocate_realloc_preserves_symbolic_and_uninitialized_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 8, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto byte = f.ctx.fresh( "realloc_byte", f.ctx.bv_sort( 8 ) );
        f.store( f.offset( old, 1 ), byte );
        f.store( f.offset( old, 6 ), f.ctx.bv_val( 0xab, 8 ) );
        const auto fresh = f.reallocate( old, 12 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( f.offset( fresh, 1 ), 1 ),
            .expected = byte,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( fresh, 6 ), 1 ).numeral_u64(),
            .expected = 0xabu,
        } );
        for ( const auto offset : { 0u, 2u, 3u, 4u, 5u, 7u, 8u, 11u } )
        {
            const auto uninitialized_step = f.memory.load( std::move( f.state ),
                f.offset( fresh, offset ), f.load_spec( 1 ) );

            f.check_fault( {
                .step = uninitialized_step,
                .expected = mem::FaultKind::Uninitialized,
            } );
        }
    } );
}

SYMSALA_TEST( reallocate_symbolic_prefix_survives_multiple_resizes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 8, mem::StorageDuration::Heap,
            mem::InitialContents::Symbolic );
        const auto expected = f.load( old, 8 );
        const auto larger = f.reallocate( old, 16 );
        const auto smaller = f.reallocate( larger, 8 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( smaller, 8 ),
            .expected = expected,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), larger, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( reallocate_realloc_preserves_bytes_across_page_boundaries )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 600 );
        f.fill( old, f.ctx.bv_val( 0xab, 8 ), 600 );
        f.store( f.offset( old, 254 ), f.ctx.bv_val( 0x12345678, 32 ) );
        f.store( f.offset( old, 599 ), f.ctx.bv_val( 0xcd, 8 ) );
        const auto larger = f.reallocate( old, 700 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( larger, 254 ), 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( larger, 599 ), 1 ).numeral_u64(),
            .expected = 0xcdu,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), f.offset( larger, 600 ),
            f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        const auto smaller = f.reallocate( larger, 300 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( smaller, 254 ), 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );

        const auto out_of_bounds_step = f.memory.load(
            std::move( f.state ), f.offset( smaller, 299 ),
            f.load_spec( 2 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

SYMSALA_TEST( reallocate_zero_size_heap_can_be_resized )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto empty = f.allocate( 0 );
        const auto fresh = f.reallocate( empty, 4 );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), empty );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), fresh, f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );
        const auto result = f.reallocate( fresh, 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = result.numeral_u64(),
            .expected = 0u,
        } );

        const auto invalid_free_step_2 = f.memory.reallocate(
            std::move( f.state ), fresh, f.pointer( 0 ) );

        f.check_fault( {
            .step = invalid_free_step_2,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( reallocate_zero_extent_retires_the_old_heap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        const auto result = f.reallocate( old, 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = result.numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( f.state ).size(),
            .expected = 1u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), old, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), old );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
    } );
}

SYMSALA_TEST( reallocate_invalid_pointer_is_rejected_even_for_zero_extent )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        const auto stack = f.allocate_stack( 4, 1 );
        const auto global = f.allocate( 4, mem::StorageDuration::Global );
        f.store( old, f.ctx.bv_val( 99, 32 ) );

        for ( const auto &pointer : { f.offset( old, 1 ), stack, global,
            f.pointer( f.memory.layout().max() ) } )
        {
            for ( const auto size : { 0u, 4u } )
            {
                const auto invalid_free_step = f.memory.reallocate(
                    std::move( f.state ), pointer, f.pointer( size ) );

                f.check_fault( {
                    .step = invalid_free_step,
                    .expected = mem::FaultKind::InvalidFree,
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( old, 4 ).numeral_u64(),
            .expected = 99u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( stack, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( global, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( reallocate_freed_or_retired_pointer_cannot_be_reallocated )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto heap = f.allocate( 4 );
        const auto stack = f.allocate_stack( 4, 9 );
        f.deallocate( heap );
        f.retire_scope( 9 );

        for ( const auto &pointer : { heap, stack } )
        {
            const auto invalid_free_step = f.memory.reallocate(
                std::move( f.state ), pointer, f.pointer( 4 ) );

            f.check_fault( {
                .step = invalid_free_step,
                .expected = mem::FaultKind::InvalidFree,
            } );
        }
    } );
}

SYMSALA_TEST( reallocate_symbolic_arguments_have_complete_guarded_outcomes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto kind : { 0u, 1u, 2u, 3u } )
        {
            subtest( std::to_string( kind ), [ = ]
            {
                SymbolicBulkFixture f( bits );

                const auto old = f.allocate( 4 );
                const auto symbolic = f.symbolic_pointer( "realloc_arg" );
                const auto pointer = kind == 0
                    ? old
                    : kind == 3
                        ? f.pointer( 0 )
                        : symbolic;
                const auto size = kind == 0 || kind == 3
                    ? symbolic
                    : f.pointer( kind == 1 ? 4 : 0 );
                const auto eligible = symbolic == f.pointer( 0 ) || symbolic == old;
                const auto expected = kind == 0 || kind == 3
                    ? ule( size, f.pointer( f.memory.layout().max() - 4 ) )
                    : eligible;

                const auto step = f.memory.reallocate(
                    f.memory.fork( f.state ), pointer, size );

                f.check_partition( step );
                f.check_equivalent( {
                    .actual = f.success_guard( step ),
                    .expected = expected,
                } );
                f.check_equivalent( {
                    .actual = f.fault_guard( step, mem::FaultKind::InvalidFree ),
                    .expected = kind == 0 || kind == 3
                        ? f.ctx.FALSE
                        : !eligible,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.load( old, 4 ).numeral_u64(),
                    .expected = 0u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( reallocate_malformed_and_foreign_realloc_arguments )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        const auto boolean = f.ctx.bool_val( false );
        const auto wrong_width = f.ctx.bv_val( *old.numeral_u64(), bits + 8 );

        const auto unsupported_step = f.memory.reallocate(
            std::move( f.state ), boolean, f.pointer( 4 ) );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_2 = f.memory.reallocate(
            std::move( f.state ), wrong_width, f.pointer( 0 ) );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_3 = f.memory.reallocate( std::move( f.state ), old, boolean );

        f.check_incomplete( {
            .step = unsupported_step_3,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.reallocate( std::move( f.state ),
                Expr{}, f.pointer( 0 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.reallocate( std::move( f.state ),
                old, Expr{} ) );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto foreign = other.terms().bv_val( 0, bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.reallocate( std::move( f.state ),
                foreign, f.pointer( 0 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.reallocate( std::move( f.state ),
                old, foreign ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( old, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( reallocate_failure_preserves_old_storage_even_when_shrinking )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        f.store( old, f.ctx.bv_val( 55, 32 ) );
        f.allocate( f.memory.layout().max() - 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );

        for ( const auto size : { 2u, 4u, 8u } )
        {
            const auto resource_limit_step = f.memory.reallocate(
                std::move( f.state ), old, f.pointer( size ) );

            f.check_incomplete( {
                .step = resource_limit_step,
                .expected = mem::IncompleteKind::ResourceLimit,
            } );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( old, 4 ).numeral_u64(),
                .expected = 55u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.allocator( f.state ).size(),
                .expected = 2u,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.reallocate( old, 0 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.reallocate( f.pointer( 0 ), 0 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( reallocate_extent_is_not_narrowed_before_capacity_checks )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        const auto too_large = bv_power_of_two( f.ctx, bits, 128 );

        const auto resource_limit_step = f.memory.reallocate(
            std::move( f.state ), old, too_large );

        f.check_incomplete( {
            .step = resource_limit_step,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( old, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        const auto fresh = MemoryFixture::accept( f.state, f.memory.reallocate(
            std::move( f.state ), old, f.ctx.bv_val( 3, 128 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = fresh.width(),
            .expected = bits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 1 ).numeral_u64(),
            .expected = 0u,
        } );

        const auto out_of_bounds_step = f.memory.load(
            std::move( f.state ), fresh, f.load_spec( 4 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

SYMSALA_TEST( reallocate_failed_allocation_does_not_consume_ids_or_addresses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 1 );
        f.store( old, f.ctx.bv_val( 0xab, 8 ) );

        const auto resource_limit_step = f.memory.reallocate(
            std::move( f.state ), old, f.pointer( f.memory.layout().max() ) );

        f.check_incomplete( {
            .step = resource_limit_step,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        const auto fresh = f.reallocate( old, 2 );
        const auto *allocation = f.allocator( f.state )
            .find( *fresh.numeral_u64() );

        SYMSALA_CHECK( allocation );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocation->id,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = fresh.numeral_u64(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 1 ).numeral_u64(),
            .expected = 0xabu,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), f.offset( fresh, 1 ),
            f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );
    } );
}

SYMSALA_TEST( reallocate_realloc_at_last_address_can_free_without_allocating )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.allocate( f.memory.layout().max() - 1, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto last = f.allocate( 1 );
        f.store( last, f.ctx.bv_val( 0xab, 8 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = last.numeral_u64(),
            .expected = f.memory.layout().max(),
        } );

        const auto resource_limit_step = f.memory.reallocate(
            std::move( f.state ), last, f.pointer( 1 ) );

        f.check_incomplete( {
            .step = resource_limit_step,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( last, 1 ).numeral_u64(),
            .expected = 0xabu,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.reallocate( last, 0 ).numeral_u64(),
            .expected = 0u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( f.state ), last, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( reallocate_realloc_is_path_local )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto old = f.allocate( 4 );
        f.store( old, f.ctx.bv_val( 42, 32 ) );
        auto child = f.memory.fork( f.state );
        const auto fresh = MemoryFixture::accept( child,
            f.memory.reallocate( std::move( child ), old, f.pointer( 8 ) ) );

        const auto use_after_lifetime_step = f.memory.load(
            std::move( child ), old, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( old, 4 ).numeral_u64(),
            .expected = 42u,
        } );

        const auto invalid_free_step = f.memory.deallocate(
            std::move( f.state ), fresh );

        f.check_fault( {
            .step = invalid_free_step,
            .expected = mem::FaultKind::InvalidFree,
        } );
        f.deallocate( old );

        const auto value = MemoryFixture::accept( child,
            f.memory.load( std::move( child ), fresh, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( reallocate_many_reallocations_do_not_keep_invalid_metadata_pointers )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        auto address = f.allocate( 1 );
        f.store( address, f.ctx.bv_val( 42, 8 ) );

        for ( u64 i = 0; i < 257; ++i )
        {
            const auto old = address;
            address = f.reallocate( old, i % 16 + 1 );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( address, 1 ).numeral_u64(),
                .expected = 42u,
            } );

            const auto use_after_lifetime_step = f.memory.load(
                std::move( f.state ), old, f.load_spec( 1 ) );

            f.check_fault( {
                .step = use_after_lifetime_step,
                .expected = mem::FaultKind::UseAfterLifetime,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( f.state ).size(),
            .expected = 258u,
        } );
    } );
}

SYMSALA_TEST( reallocate_realloc_copies_internal_bytes_without_user_read_permission )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        mem::AllocRequest request{ .size = f.pointer( 4 ),
            .contents = mem::InitialContents::Zero,
            .permissions = { .read = false, .write = false } };
        const auto old = MemoryFixture::accept( f.state,
            f.memory.allocate( std::move( f.state ), request ) ).base;
        const auto fresh = f.reallocate( old, 8 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 0u,
        } );

        f.store( fresh, f.ctx.bv_val( 71, 32 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 4 ).numeral_u64(),
            .expected = 71u,
        } );
    } );
}

SYMSALA_TEST( reallocate_memoryaccess_realloc_does_not_rewrite_pointer_slots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ) }, {}, bits );

        const auto old = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, old, 4, f.value( 17, 32 ) );
        f.set_local( 0, old );
        const auto fresh = f.memory->reallocate(
            *f.state, old, f.value( 8, bits ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, fresh, 4 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.memory->load( *f.state, f.local( 0 ),
                pointer_bytes( bits ) ),
            .expected = old,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->load( *f.state, old, 4 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( reallocate_memoryaccess_failure_preserves_old_heap_and_frame )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.set_local( 0, 29 );
        const auto old = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, old, 4, f.value( 41, 32 ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->reallocate( *f.state, f.local( 0 ), f.value( 0, bits ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->reallocate( *f.state, old, f.ctx.TRUE ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, old, 4 ).numeral_u64(),
            .expected = 41u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.local( 0 ), 4 ).numeral_u64(),
            .expected = 29u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frames.size(),
            .expected = 1u,
        } );

        const auto used = *old.numeral_u64() + 3;
        f.memory->allocate( *f.state, mem::AllocRequest{
            .size = f.value( f.memory->layout().max() - used, bits ) } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->reallocate( *f.state, old, f.value( 8, bits ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, old, 4 ).numeral_u64(),
            .expected = 41u,
        } );
    } );
}

} // namespace sala::sym::test
