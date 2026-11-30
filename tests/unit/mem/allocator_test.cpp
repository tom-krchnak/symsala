#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory_inspection.hpp"
#include "fixture/allocator.hpp"
#include "mem/memory.hpp"
#include "mem/data.hpp"
#include "expr/context.hpp"
#include "smt/context.hpp"

#include <limits>
#include <vector>

namespace sala::sym::test
{

SYMSALA_TEST( empty_memory_storage )
{
    mem::State state;
    const auto &readonly = state;

    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        mem::memory_data( state ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        mem::memory_data( readonly ) );
}

SYMSALA_TEST( stack_batch_matches_ordered_allocation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        smt::Context solver_context( smt::ProviderKind::Z3 );
        auto &ctx = solver_context.terms();
        mem::Memory memory( ctx, TargetLayout{ .ptr_bits = bits } );
        auto original = memory.initial();
        auto batched = memory.fork( original );
        auto ordered = memory.fork( original );
        const std::array< u64, 3 > sizes{ 3, 0, 8 };
        std::vector< Expr > bases;
        SYMSALA_CHECK( memory.allocate_stack_batch( batched, 1, sizes, bases ) );

        for ( u64 i = 0; i < sizes.size(); ++i )
        {
            auto step = memory.allocate( std::move( ordered ), mem::AllocRequest{
                .size = ctx.bv_val( sizes[ i ], bits ),
                .duration = mem::StorageDuration::Stack,
                .scope = 1
            } );
            SYMSALA_CHECK( step[ 0 ].is_success() );
            SYMSALA_CHECK( bases.at( i ).identical( step[ 0 ].value().base ) );
            ordered = std::move( step[ 0 ].state() );
            const auto base = *bases[ i ].numeral_u64();
            const auto &data = mem::memory_data( std::as_const( batched ) );
            SYMSALA_CHECK( data.allocator.concrete().find( base )->id == step[ 0 ].value().object );
            SYMSALA_CHECK( data.storage.read( base ).initialized.is_false() );
            SYMSALA_CHECK( !mem::memory_data( std::as_const( original ) ).allocator.concrete().find( base ) );
        }
    } );
}

SYMSALA_TEST( stack_batch_failure_rolls_back )
{
    smt::Context solver_context( smt::ProviderKind::Z3 );
    auto &ctx = solver_context.terms();
    mem::Memory memory( ctx, TargetLayout{ .ptr_bits = 32 } );
    auto state = memory.initial();
    const std::array< u64, 2 > oversized{ 1, 0xffffffffu };
    std::vector< Expr > bases{ ctx.bv_val( 99, 32 ) };
    SYMSALA_CHECK( !memory.allocate_stack_batch( state, 1, oversized, bases ) );
    SYMSALA_CHECK( bases.size() == 1 && bases.front().numeral_u64() == 99 );

    const std::array< u64, 1 > small{ 1 };
    SYMSALA_CHECK( memory.allocate_stack_batch( state, 1, small, bases ) );
    SYMSALA_CHECK( bases.size() == 1 && bases.front().numeral_u64() == 1 );
    SYMSALA_CHECK( mem::memory_data( std::as_const( state ) ).allocator.concrete().find( 1 )->id == 1 );
}

SYMSALA_TEST( placement_and_metadata )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto first = f.allocate( 3, mem::StorageDuration::Global );
        const auto second = f.allocate( 4, mem::StorageDuration::Heap, {}, 16,
            mem::Permissions{ .write = false } );

        SYMSALA_CHECK_EQUAL( {
            .actual = first.id,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.base,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.size,
            .expected = 3u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.duration,
            .expected = mem::StorageDuration::Global,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = second.id,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = second.base,
            .expected = 16u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( !f.ledger.find( 0 ) );
        SYMSALA_CHECK( !f.ledger.find( 4 ) );
        SYMSALA_CHECK( !f.ledger.find( 15 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.find( 17 )->id,
            .expected = second.id,
        } );
        SYMSALA_CHECK( !f.ledger.find( 20 ) );
        SYMSALA_CHECK( !f.ledger.check_access(
            second.base, 4, mem::AccessKind::Read ) );

        f.check_fault( {
            .address = second.base,
            .extent = 1,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::PermissionDenied,
        } );
    } );
}

SYMSALA_TEST( bounds_and_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto first = f.allocate( 4 );
        const auto second = f.allocate( 4 );
        const auto write_only = f.allocate( 4, mem::StorageDuration::Heap, {}, 1,
            mem::Permissions{ .read = false } );

        SYMSALA_CHECK( !f.ledger.check_access(
            first.base + 3, 1, mem::AccessKind::Read ) );
        SYMSALA_CHECK( !f.ledger.check_access(
            second.base, 4, mem::AccessKind::Write ) );

        f.check_fault( {
            .address = first.base + 3,
            .extent = 2,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::OutOfBounds,
        } );
        f.check_fault( {
            .address = first.base,
            .extent = std::numeric_limits< u64 >::max(),
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::OutOfBounds,
        } );
        f.check_fault( {
            .address = 0,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        f.check_fault( {
            .address = first.base,
            .extent = 0,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        f.check_fault( {
            .address = write_only.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::PermissionDenied,
        } );

        SYMSALA_CHECK( !f.ledger.check_access(
            write_only.base, 4, mem::AccessKind::Write ) );
    } );
}

SYMSALA_TEST( zero_size_allocations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto heap = f.allocate( 0 );
        const auto stack = f.allocate( 0, mem::StorageDuration::Stack, 7 );
        const auto global = f.allocate( 0, mem::StorageDuration::Global );

        SYMSALA_CHECK_EQUAL( {
            .actual = stack.base,
            .expected = heap.base + 1,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = global.base,
            .expected = stack.base + 1,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.find( heap.base )->size,
            .expected = 0u,
        } );

        f.check_fault( {
            .address = heap.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        f.check_fault( {
            .address = stack.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        f.check_fault( {
            .address = global.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        SYMSALA_CHECK( !f.ledger.deallocate( heap.base ) );

        f.check_invalid_free( heap.base );
        f.check_invalid_free( stack.base );
        f.check_invalid_free( global.base );
    } );
}

SYMSALA_TEST( invalid_request_atomicity )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const std::array alignment_cases = { 0u, 3u };

        for_subtests( combinations( alignment_cases ),
            [ & ]( const auto alignment )
        {
            const auto result = f.ledger.allocate( f.layout,
                mem::AllocRequest{ .alignment = alignment }, 4 );

            SYMSALA_CHECK( !result.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = result.error().incomplete().kind,
                .expected = mem::IncompleteKind::Unsupported,
            } );
        } );

        const auto result = f.ledger.allocate( f.layout,
            mem::AllocRequest{ .duration = mem::StorageDuration::Stack }, 4 );

        SYMSALA_CHECK( !result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 0u,
        } );

        const auto allocation = f.allocate( 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = allocation.base,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocation.id,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( address_space_exhaustion )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto allocation = f.allocate( f.layout.max() );

        SYMSALA_CHECK_EQUAL( {
            .actual = allocation.base,
            .expected = 1u,
        } );
        SYMSALA_CHECK( !f.ledger.check_access(
            f.layout.max(), 1, mem::AccessKind::Write ) );

        const auto result = f.ledger.allocate( f.layout, mem::AllocRequest{}, 1 );

        SYMSALA_CHECK( !result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.error().incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( alignment_overflow )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        f.allocate( f.layout.max() - 4 );
        const auto result = f.ledger.allocate(
            f.layout, mem::AllocRequest{ .alignment = 16 }, 1 );

        SYMSALA_CHECK( !result.has_value() );

        const auto allocation = f.allocate( 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = allocation.id,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocation.base,
            .expected = f.layout.max() - 3,
        } );
    } );
}

SYMSALA_TEST( heap_lifetime )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto heap = f.allocate( 4 );
        const auto global = f.allocate( 4, mem::StorageDuration::Global );
        const auto stack = f.allocate( 4, mem::StorageDuration::Stack, 1 );

        SYMSALA_CHECK( !f.ledger.deallocate( 0 ) );

        f.check_invalid_free( heap.base + 1 );
        f.check_invalid_free( global.base );
        f.check_invalid_free( stack.base );
        f.check_invalid_free( stack.base + stack.size );

        SYMSALA_CHECK( f.ledger.find( heap.base )->live );
        SYMSALA_CHECK( !f.ledger.deallocate( heap.base ) );
        SYMSALA_CHECK( !f.ledger.find( heap.base )->live );

        f.check_invalid_free( heap.base );
        f.check_fault( {
            .address = heap.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        f.check_fault( {
            .address = heap.base + 3,
            .extent = 1,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        const auto next = f.allocate( 4 );

        SYMSALA_CHECK( next.base > stack.base );
    } );
}

SYMSALA_TEST( stack_scopes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto first = f.allocate( 4, mem::StorageDuration::Stack, 0 );
        const auto other = f.allocate( 4, mem::StorageDuration::Stack, 1 );
        const auto last = f.allocate( 4, mem::StorageDuration::Stack, 0 );
        const auto empty = f.allocate( 0, mem::StorageDuration::Stack, 0 );
        const auto heap = f.allocate( 4 );
        const auto global = f.allocate( 4, mem::StorageDuration::Global );

        f.ledger.retire_scope( 0 );
        f.ledger.retire_scope( 0 );
        f.ledger.retire_scope( 999 );

        f.check_fault( {
            .address = first.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        f.check_fault( {
            .address = last.base,
            .extent = 1,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK( !f.ledger.find( empty.base )->live );
        SYMSALA_CHECK( !f.ledger.check_access(
            other.base, 4, mem::AccessKind::Read ) );
        SYMSALA_CHECK( !f.ledger.check_access(
            heap.base, 4, mem::AccessKind::Read ) );
        SYMSALA_CHECK( !f.ledger.check_access(
            global.base, 4, mem::AccessKind::Read ) );
    } );
}

SYMSALA_TEST( forked_lifetimes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto heap = f.allocate( 4 );
        const auto stack = f.allocate( 4, mem::StorageDuration::Stack, 1 );
        auto child = f.ledger;

        SYMSALA_CHECK( !child.deallocate( heap.base ) );

        child.retire_scope( 1 );

        SYMSALA_CHECK( f.ledger.find( heap.base )->live );
        SYMSALA_CHECK( f.ledger.find( stack.base )->live );
        SYMSALA_CHECK( !child.find( heap.base )->live );
        SYMSALA_CHECK( !child.find( stack.base )->live );

        const auto result = child.allocate( f.layout, mem::AllocRequest{}, 4 );

        SYMSALA_CHECK( result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.size(),
            .expected = 3u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( empty_allocator )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 0u,
        } );
        SYMSALA_CHECK( !f.ledger.find( 0 ) );
        SYMSALA_CHECK( !f.ledger.find( 1 ) );
        SYMSALA_CHECK( !f.ledger.find( f.layout.max() ) );
        SYMSALA_CHECK( !f.ledger.deallocate( 0 ) );

        f.check_invalid_free( 1 );
        f.check_invalid_free( f.layout.max() );
        f.check_fault( {
            .address = 1,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        f.ledger.retire_scope( 0 );
        const auto first = f.allocate( 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = first.base,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.id,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( aligned_cursor )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        f.allocate( 15 );
        const auto aligned = f.allocate( 16, mem::StorageDuration::Heap, {}, 16 );
        const auto next = f.allocate( 1, mem::StorageDuration::Heap, {}, 16 );

        SYMSALA_CHECK_EQUAL( {
            .actual = aligned.base,
            .expected = 16u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = next.base,
            .expected = 32u,
        } );
        SYMSALA_CHECK( !f.ledger.check_access(
            aligned.base + 15, 1, mem::AccessKind::Write ) );

        f.check_fault( {
            .address = aligned.base + 15,
            .extent = 2,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

SYMSALA_TEST( maximum_alignment )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const u64 alignment = u64( 1 ) << ( bits - 1 );
        const auto aligned = f.allocate( 1,
            mem::StorageDuration::Heap, {}, alignment );
        const auto next = f.allocate( 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = aligned.base,
            .expected = alignment,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = next.base,
            .expected = alignment + 1,
        } );
        SYMSALA_CHECK( !f.ledger.find( alignment - 1 ) );
        SYMSALA_CHECK( !f.ledger.check_access(
            aligned.base, 1, mem::AccessKind::Read ) );

        f.check_invalid_free( alignment - 1 );
    } );
}

SYMSALA_TEST( padding_and_capacity )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        f.allocate( f.layout.max() - 31 );

        const auto rejected = f.ledger.allocate(
            f.layout, mem::AllocRequest{ .alignment = 16 }, 17 );

        SYMSALA_CHECK( !rejected.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = rejected.error().incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 1u,
        } );

        const auto last = f.allocate( 16, mem::StorageDuration::Heap, {}, 16 );

        SYMSALA_CHECK_EQUAL( {
            .actual = last.base,
            .expected = f.layout.max() - 15,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = last.id,
            .expected = 2u,
        } );
        SYMSALA_CHECK( !f.ledger.check_access(
            last.base, 16, mem::AccessKind::Write ) );
        SYMSALA_CHECK( !f.ledger.check_access(
            f.layout.max(), 1, mem::AccessKind::Read ) );

        f.check_fault( {
            .address = f.layout.max(),
            .extent = 2,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        const auto exhausted = f.ledger.allocate(
            f.layout, mem::AllocRequest{}, 1 );

        SYMSALA_CHECK( !exhausted.has_value() );
    } );
}

SYMSALA_TEST( zero_size_at_limit )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        f.allocate( f.layout.max() - 1 );
        const auto empty = f.allocate( 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = empty.base,
            .expected = f.layout.max(),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = empty.size,
            .expected = 0u,
        } );

        f.check_fault( {
            .address = empty.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        SYMSALA_CHECK( !f.ledger.deallocate( empty.base ) );
        SYMSALA_CHECK( !f.ledger.find( empty.base )->live );

        const std::array size_cases = { u64( 0 ), u64( 1 ) };

        for_subtests( combinations( size_cases ),
            [ & ]( const auto size )
        {
            const auto result = f.ledger.allocate(
                f.layout, mem::AllocRequest{}, size );

            SYMSALA_CHECK( !result.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = result.error().incomplete().kind,
                .expected = mem::IncompleteKind::ResourceLimit,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.ledger.size(),
                .expected = 2u,
            } );
        } );
    } );
}

SYMSALA_TEST( oversized_request )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto first = f.allocate( 1 );
        const auto result = f.ledger.allocate(
            f.layout, mem::AllocRequest{}, f.layout.max() );

        SYMSALA_CHECK( !result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.error().incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.ledger.find( first.base )->live );

        const auto next = f.allocate( 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = next.base,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = next.id,
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( zero_size_tombstones )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto empty = f.allocate( 0, mem::StorageDuration::Heap, {}, 16 );
        const auto next = f.allocate( 1, mem::StorageDuration::Heap, {}, 16 );

        SYMSALA_CHECK_EQUAL( {
            .actual = empty.base,
            .expected = 16u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = next.base,
            .expected = 32u,
        } );
        SYMSALA_CHECK( !f.ledger.find( empty.base + 1 ) );

        f.check_invalid_free( empty.base + 1 );
        f.check_fault( {
            .address = empty.base,
            .extent = 1,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        SYMSALA_CHECK( !f.ledger.deallocate( empty.base ) );

        f.check_invalid_free( empty.base );
        const auto later = f.allocate( 0 );

        SYMSALA_CHECK( later.base > next.base );
        SYMSALA_CHECK( !f.ledger.find( empty.base )->live );
        SYMSALA_CHECK( f.ledger.find( next.base )->live );
    } );
}

SYMSALA_TEST( adjacent_bases )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto first = f.allocate( 4 );
        const auto second = f.allocate( 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = second.base,
            .expected = first.base + first.size,
        } );

        f.check_invalid_free( first.base + first.size - 1 );
        SYMSALA_CHECK( !f.ledger.deallocate( first.base + first.size ) );
        SYMSALA_CHECK( f.ledger.find( first.base )->live );
        SYMSALA_CHECK( !f.ledger.find( second.base )->live );
        SYMSALA_CHECK( !f.ledger.check_access(
            first.base, first.size, mem::AccessKind::Read ) );

        f.check_invalid_free( second.base );
        f.check_invalid_free( second.base + second.size );
        f.check_fault( {
            .address = second.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( allocation_after_retirement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto scope = std::numeric_limits< mem::ScopeId >::max();
        f.ledger.retire_scope( scope );
        const auto old = f.allocate( 4, mem::StorageDuration::Stack, scope );

        SYMSALA_CHECK( !f.ledger.check_access(
            old.base, 4, mem::AccessKind::Read ) );

        f.ledger.retire_scope( scope );

        const auto fresh = f.allocate( 4, mem::StorageDuration::Stack, scope );
        const auto heap = f.allocate( 4, mem::StorageDuration::Heap, scope );
        const auto global = f.allocate( 4, mem::StorageDuration::Global, scope );

        f.check_fault( {
            .address = old.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK( !f.ledger.check_access(
            fresh.base, 4, mem::AccessKind::Read ) );

        f.ledger.retire_scope( scope );

        f.check_invalid_free( fresh.base );
        f.check_fault( {
            .address = fresh.base,
            .extent = 1,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK( f.ledger.find( heap.base )->live );
        SYMSALA_CHECK( f.ledger.find( global.base )->live );
    } );
}

SYMSALA_TEST( no_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto blocked = f.allocate( 4, mem::StorageDuration::Heap, {}, 1,
            mem::Permissions{ .read = false, .write = false } );

        f.check_fault( {
            .address = blocked.base,
            .extent = 4,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::PermissionDenied,
        } );
        f.check_fault( {
            .address = blocked.base,
            .extent = 4,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::PermissionDenied,
        } );

        SYMSALA_CHECK( !f.ledger.deallocate( blocked.base ) );

        f.check_fault( {
            .address = blocked.base,
            .extent = 4,
            .kind = mem::AccessKind::Read,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        f.check_fault( {
            .address = blocked.base,
            .extent = 4,
            .kind = mem::AccessKind::Write,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( copy_assignment )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        const auto heap = f.allocate( 4 );
        const auto stack = f.allocate( 4, mem::StorageDuration::Stack, 3 );

        mem::Allocator child;
        child.allocate( f.layout, mem::AllocRequest{}, 99 );
        child = f.ledger;

        SYMSALA_CHECK_EQUAL( {
            .actual = child.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( !child.find( 99 ) );

        f.ledger.deallocate( heap.base );
        f.ledger.retire_scope( 3 );

        SYMSALA_CHECK( child.find( heap.base )->live );
        SYMSALA_CHECK( child.find( stack.base )->live );

        const auto result = child.allocate( f.layout, mem::AllocRequest{}, 1 );

        SYMSALA_CHECK( result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.value().id,
            .expected = 3u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.value().base,
            .expected = stack.base + stack.size,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = 2u,
        } );
    } );
}

SYMSALA_TEST( lookup_stability )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        AllocatorFixture f( bits );

        std::vector< mem::Allocator::Allocation > allocations;
        u64 next_address = 1;

        for ( u64 i = 0; i < 513; ++i )
        {
            const u64 alignment = u64( 1 ) << ( i % 5 );
            const u64 size = i % 17;
            const auto allocation = f.allocate(
                size, mem::StorageDuration::Heap, {}, alignment );
            const u64 remainder = next_address % alignment;
            const u64 padding = remainder == 0
                ? 0
                : alignment - remainder;

            SYMSALA_CHECK_EQUAL( {
                .actual = allocation.base,
                .expected = next_address + padding,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = allocation.id,
                .expected = i + 1,
            } );
            if ( padding )
                SYMSALA_CHECK( !f.ledger.find( allocation.base - 1 ) );

            next_address = allocation.base + ( size == 0 ? 1 : size );
            allocations.push_back( allocation );
        }

        for ( u64 i = 0; i < allocations.size(); ++i )
        {
            const auto &allocation = allocations[ i ];
            if ( i % 2 == 0 )
                SYMSALA_CHECK( !f.ledger.deallocate( allocation.base ) );

            const auto *found = f.ledger.find( allocation.base );

            SYMSALA_CHECK( found );
            SYMSALA_CHECK_EQUAL( {
                .actual = found->id,
                .expected = allocation.id,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = found->size,
                .expected = allocation.size,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = found->live,
                .expected = i % 2 != 0,
            } );

            if ( allocation.size )
            {
                const auto *last = f.ledger.find(
                    allocation.base + allocation.size - 1 );

                SYMSALA_CHECK( last );
                SYMSALA_CHECK_EQUAL( {
                    .actual = last->id,
                    .expected = allocation.id,
                } );
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.ledger.size(),
            .expected = allocations.size(),
        } );

        SYMSALA_CHECK( !f.ledger.find( next_address ) );
    } );
}

SYMSALA_TEST( memory_operations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        smt::Context owner( smt::ProviderKind::Z3 );
        auto &ctx = owner.terms();
        mem::Memory memory( ctx, TargetLayout{ .ptr_bits = bits } );
        auto state = memory.initial();
        mem::AllocRequest request{ .size = ctx.bv_val( 4, bits ),
            .duration = mem::StorageDuration::Stack, .scope = 3,
            .contents = mem::InitialContents::Zero };

        auto allocated = memory.allocate( std::move( state ), request );
        SYMSALA_CHECK( allocated.first.is_success() );

        const auto pointer = allocated.first.value().base;
        state = std::move( allocated.first.state() );

        auto child = memory.fork( state );
        MemoryInspection::allocator( child ).retire_scope( 3 );
        mem::LoadSpec spec{ .access = {
            .value_bits = 32, .byte_extent = 4 },
            .enable = ctx.bool_val( true ) };
        const auto retired = memory.load( std::move( child ), pointer, spec );

        SYMSALA_CHECK( !retired.first.is_success() );
        SYMSALA_CHECK_EQUAL( {
            .actual = retired.first.fault().kind,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto live = memory.load( std::move( state ), pointer, spec );
        SYMSALA_CHECK( live.first.is_success() );
    } );
}

} // namespace sala::sym::test
