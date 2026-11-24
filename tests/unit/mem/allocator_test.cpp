#include "framework.hpp"
#include "fixture/allocator.hpp"
#include "mem/memory.hpp"
#include "mem/storage.hpp"
#include "expr/context.hpp"

#include <limits>
#include <vector>


namespace sala::sym::test
{

SYMSALA_TEST( allocator )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "placement_and_metadata", [ = ]
        {
            AllocatorFixture f( bits );
            const auto first = f.allocate( 3, mem::StorageDuration::Global );
            const auto second = f.allocate( 4, mem::StorageDuration::Heap, {}, 16,
                mem::Permissions{ .write = false } );

            SYMSALA_CHECK_EQUAL( first.id, 1u );
            SYMSALA_CHECK_EQUAL( first.base, 1u );
            SYMSALA_CHECK_EQUAL( first.size, 3u );
            SYMSALA_CHECK_EQUAL( first.duration, mem::StorageDuration::Global );
            SYMSALA_CHECK_EQUAL( second.id, 2u );
            SYMSALA_CHECK_EQUAL( second.base, 16u );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 2u );
            SYMSALA_CHECK( !f.ledger.find( 0 ) );
            SYMSALA_CHECK( !f.ledger.find( 4 ) );
            SYMSALA_CHECK( !f.ledger.find( 15 ) );
            SYMSALA_CHECK_EQUAL( f.ledger.find( 17 )->id, second.id );
            SYMSALA_CHECK( !f.ledger.find( 20 ) );
            SYMSALA_CHECK( !f.ledger.check_access( second.base, 4, mem::AccessKind::Read ) );

            f.fault( second.base, 1, mem::AccessKind::Write, mem::FaultKind::PermissionDenied );
        } );

        subtest( prefix + "bounds_and_permissions", [ = ]
        {
            AllocatorFixture f( bits );
            const auto first = f.allocate( 4 );
            const auto second = f.allocate( 4 );
            const auto write_only = f.allocate( 4, mem::StorageDuration::Heap, {}, 1,
                mem::Permissions{ .read = false } );

            SYMSALA_CHECK( !f.ledger.check_access( first.base + 3, 1, mem::AccessKind::Read ) );
            SYMSALA_CHECK( !f.ledger.check_access( second.base, 4, mem::AccessKind::Write ) );

            f.fault( first.base + 3, 2, mem::AccessKind::Read, mem::FaultKind::OutOfBounds );
            f.fault( first.base, std::numeric_limits< u64 >::max(), mem::AccessKind::Read,
                mem::FaultKind::OutOfBounds );
            f.fault( 0, 1, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );
            f.fault( first.base, 0, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );
            f.fault( write_only.base, 1, mem::AccessKind::Read, mem::FaultKind::PermissionDenied );

            SYMSALA_CHECK( !f.ledger.check_access( write_only.base, 4, mem::AccessKind::Write ) );
        } );

        subtest( prefix + "zero_size_allocations", [ = ]
        {
            AllocatorFixture f( bits );
            const auto heap = f.allocate( 0 );
            const auto stack = f.allocate( 0, mem::StorageDuration::Stack, 7 );
            const auto global = f.allocate( 0, mem::StorageDuration::Global );

            SYMSALA_CHECK_EQUAL( stack.base, heap.base + 1 );
            SYMSALA_CHECK_EQUAL( global.base, stack.base + 1 );
            SYMSALA_CHECK_EQUAL( f.ledger.find( heap.base )->size, 0u );

            f.fault( heap.base, 1, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );
            f.fault( stack.base, 1, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );
            f.fault( global.base, 1, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );

            SYMSALA_CHECK( !f.ledger.deallocate( heap.base ) );

            f.invalid_free( heap.base );
            f.invalid_free( stack.base );
            f.invalid_free( global.base );
        } );

        subtest( prefix + "invalid_requests_do_not_consume_ids_or_addresses", [ = ]
        {
            AllocatorFixture f( bits );
            for ( const auto alignment : { 0u, 3u } )
            {
                const auto result = f.ledger.allocate( f.layout,
                    mem::AllocRequest{ .alignment = alignment }, 4 );
                const auto *error = std::get_if< mem::Incomplete >( &result );
                SYMSALA_CHECK( error );
                SYMSALA_CHECK_EQUAL( error->kind, mem::IncompleteReason::Unsupported );
            }

            const auto result = f.ledger.allocate( f.layout,
                mem::AllocRequest{ .duration = mem::StorageDuration::Stack }, 4 );

            SYMSALA_CHECK( std::holds_alternative< mem::Incomplete >( result ) );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 0u );

            const auto allocation = f.allocate( 4 );

            SYMSALA_CHECK_EQUAL( allocation.base, 1u );
            SYMSALA_CHECK_EQUAL( allocation.id, 1u );
        } );

        subtest( prefix + "address_space_exhaustion", [ = ]
        {
            AllocatorFixture f( bits );
            const auto allocation = f.allocate( f.layout.max() );

            SYMSALA_CHECK_EQUAL( allocation.base, 1u );
            SYMSALA_CHECK( !f.ledger.check_access( f.layout.max(), 1, mem::AccessKind::Write ) );

            const auto result = f.ledger.allocate( f.layout, mem::AllocRequest{}, 1 );
            const auto *error = std::get_if< mem::Incomplete >( &result );

            SYMSALA_CHECK( error );
            SYMSALA_CHECK_EQUAL( error->kind, mem::IncompleteReason::ResourceLimit );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 1u );
        } );

        subtest( prefix + "alignment_overflow_is_atomic", [ = ]
        {
            AllocatorFixture f( bits );
            f.allocate( f.layout.max() - 4 );
            const auto result = f.ledger.allocate(
                f.layout, mem::AllocRequest{ .alignment = 16 }, 1 );

            SYMSALA_CHECK( std::holds_alternative< mem::Incomplete >( result ) );

            const auto allocation = f.allocate( 1 );

            SYMSALA_CHECK_EQUAL( allocation.id, 2u );
            SYMSALA_CHECK_EQUAL( allocation.base, f.layout.max() - 3 );
        } );

        subtest( prefix + "heap_lifetime", [ = ]
        {
            AllocatorFixture f( bits );
            const auto heap = f.allocate( 4 );
            const auto global = f.allocate( 4, mem::StorageDuration::Global );
            const auto stack = f.allocate( 4, mem::StorageDuration::Stack, 1 );

            SYMSALA_CHECK( !f.ledger.deallocate( 0 ) );

            f.invalid_free( heap.base + 1 );
            f.invalid_free( global.base );
            f.invalid_free( stack.base );
            f.invalid_free( stack.base + stack.size );

            SYMSALA_CHECK( f.ledger.find( heap.base )->live );
            SYMSALA_CHECK( !f.ledger.deallocate( heap.base ) );
            SYMSALA_CHECK( !f.ledger.find( heap.base )->live );

            f.invalid_free( heap.base );
            f.fault( heap.base, 1, mem::AccessKind::Read, mem::FaultKind::UseAfterLifetime );
            f.fault( heap.base + 3, 1, mem::AccessKind::Write, mem::FaultKind::UseAfterLifetime );
            const auto next = f.allocate( 4 );

            SYMSALA_CHECK( next.base > stack.base );
        } );

        subtest( prefix + "stack_scopes", [ = ]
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

            f.fault( first.base, 1, mem::AccessKind::Read, mem::FaultKind::UseAfterLifetime );
            f.fault( last.base, 1, mem::AccessKind::Write, mem::FaultKind::UseAfterLifetime );

            SYMSALA_CHECK( !f.ledger.find( empty.base )->live );
            SYMSALA_CHECK( !f.ledger.check_access( other.base, 4, mem::AccessKind::Read ) );
            SYMSALA_CHECK( !f.ledger.check_access( heap.base, 4, mem::AccessKind::Read ) );
            SYMSALA_CHECK( !f.ledger.check_access( global.base, 4, mem::AccessKind::Read ) );
        } );

        subtest( prefix + "fork_independent_lifetimes", [ = ]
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

            SYMSALA_CHECK( std::holds_alternative< mem::Allocator::Allocation >( result ) );
            SYMSALA_CHECK_EQUAL( child.size(), 3u );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 2u );
        } );

        subtest( prefix + "empty_allocator", [ = ]
        {
            AllocatorFixture f( bits );

            SYMSALA_CHECK_EQUAL( f.ledger.size(), 0u );
            SYMSALA_CHECK( !f.ledger.find( 0 ) );
            SYMSALA_CHECK( !f.ledger.find( 1 ) );
            SYMSALA_CHECK( !f.ledger.find( f.layout.max() ) );
            SYMSALA_CHECK( !f.ledger.deallocate( 0 ) );

            f.invalid_free( 1 );
            f.invalid_free( f.layout.max() );
            f.fault( 1, 1, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );
            f.ledger.retire_scope( 0 );

            const auto first = f.allocate( 1 );

            SYMSALA_CHECK_EQUAL( first.base, 1u );
            SYMSALA_CHECK_EQUAL( first.id, 1u );
        } );

        subtest( prefix + "already_aligned_cursor_has_no_extra_padding", [ = ]
        {
            AllocatorFixture f( bits );
            f.allocate( 15 );
            const auto aligned = f.allocate( 16, mem::StorageDuration::Heap, {}, 16 );
            const auto next = f.allocate( 1, mem::StorageDuration::Heap, {}, 16 );

            SYMSALA_CHECK_EQUAL( aligned.base, 16u );
            SYMSALA_CHECK_EQUAL( next.base, 32u );
            SYMSALA_CHECK( !f.ledger.check_access( aligned.base + 15, 1, mem::AccessKind::Write ) );

            f.fault( aligned.base + 15, 2, mem::AccessKind::Write, mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "highest_representable_alignment", [ = ]
        {
            AllocatorFixture f( bits );
            const u64 alignment = u64( 1 ) << ( bits - 1 );
            const auto aligned = f.allocate( 1, mem::StorageDuration::Heap, {}, alignment );
            const auto next = f.allocate( 1 );

            SYMSALA_CHECK_EQUAL( aligned.base, alignment );
            SYMSALA_CHECK_EQUAL( next.base, alignment + 1 );
            SYMSALA_CHECK( !f.ledger.find( alignment - 1 ) );
            SYMSALA_CHECK( !f.ledger.check_access( aligned.base, 1, mem::AccessKind::Read ) );

            f.invalid_free( alignment - 1 );
        } );

        subtest( prefix + "padding_and_size_must_both_fit", [ = ]
        {
            AllocatorFixture f( bits );
            f.allocate( f.layout.max() - 31 );

            const auto rejected = f.ledger.allocate( f.layout, mem::AllocRequest{ .alignment = 16 }, 17 );
            const auto *error = std::get_if< mem::Incomplete >( &rejected );

            SYMSALA_CHECK( error );
            SYMSALA_CHECK_EQUAL( error->kind, mem::IncompleteReason::ResourceLimit );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 1u );

            const auto last = f.allocate( 16, mem::StorageDuration::Heap, {}, 16 );

            SYMSALA_CHECK_EQUAL( last.base, f.layout.max() - 15 );
            SYMSALA_CHECK_EQUAL( last.id, 2u );
            SYMSALA_CHECK( !f.ledger.check_access( last.base, 16, mem::AccessKind::Write ) );
            SYMSALA_CHECK( !f.ledger.check_access( f.layout.max(), 1, mem::AccessKind::Read ) );

            f.fault( f.layout.max(), 2, mem::AccessKind::Read, mem::FaultKind::OutOfBounds );
            const auto exhausted = f.ledger.allocate( f.layout, mem::AllocRequest{}, 1 );

            SYMSALA_CHECK( std::holds_alternative< mem::Incomplete >( exhausted ) );
        } );

        subtest( prefix + "zero_size_at_last_address_does_not_wrap", [ = ]
        {
            AllocatorFixture f( bits );
            f.allocate( f.layout.max() - 1 );
            const auto empty = f.allocate( 0 );

            SYMSALA_CHECK_EQUAL( empty.base, f.layout.max() );
            SYMSALA_CHECK_EQUAL( empty.size, 0u );

            f.fault( empty.base, 1, mem::AccessKind::Read, mem::FaultKind::InvalidAccess );

            SYMSALA_CHECK( !f.ledger.deallocate( empty.base ) );
            SYMSALA_CHECK( !f.ledger.find( empty.base )->live );

            for ( const auto size : { u64( 0 ), u64( 1 ) } )
            {
                const auto result = f.ledger.allocate( f.layout, mem::AllocRequest{}, size );
                const auto *error = std::get_if< mem::Incomplete >( &result );

                SYMSALA_CHECK( error );
                SYMSALA_CHECK_EQUAL( error->kind, mem::IncompleteReason::ResourceLimit );
                SYMSALA_CHECK_EQUAL( f.ledger.size(), 2u );
            }
        } );

        subtest( prefix + "oversized_request_is_atomic", [ = ]
        {
            AllocatorFixture f( bits );
            const auto first = f.allocate( 1 );
            const auto result = f.ledger.allocate( f.layout, mem::AllocRequest{}, f.layout.max() );
            const auto *error = std::get_if< mem::Incomplete >( &result );

            SYMSALA_CHECK( error );
            SYMSALA_CHECK_EQUAL( error->kind, mem::IncompleteReason::ResourceLimit );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 1u );
            SYMSALA_CHECK( f.ledger.find( first.base )->live );

            const auto next = f.allocate( 1 );

            SYMSALA_CHECK_EQUAL( next.base, 2u );
            SYMSALA_CHECK_EQUAL( next.id, 2u );
        } );

        subtest( prefix + "zero_size_alignment_and_tombstones", [ = ]
        {
            AllocatorFixture f( bits );
            const auto empty = f.allocate( 0, mem::StorageDuration::Heap, {}, 16 );
            const auto next = f.allocate( 1, mem::StorageDuration::Heap, {}, 16 );

            SYMSALA_CHECK_EQUAL( empty.base, 16u );
            SYMSALA_CHECK_EQUAL( next.base, 32u );
            SYMSALA_CHECK( !f.ledger.find( empty.base + 1 ) );

            f.invalid_free( empty.base + 1 );
            f.fault( empty.base, 1, mem::AccessKind::Write, mem::FaultKind::InvalidAccess );

            SYMSALA_CHECK( !f.ledger.deallocate( empty.base ) );

            f.invalid_free( empty.base );
            const auto later = f.allocate( 0 );

            SYMSALA_CHECK( later.base > next.base );
            SYMSALA_CHECK( !f.ledger.find( empty.base )->live );
            SYMSALA_CHECK( f.ledger.find( next.base )->live );
        } );

        subtest( prefix + "adjacent_allocation_base_is_not_an_interior_pointer", [ = ]
        {
            AllocatorFixture f( bits );
            const auto first = f.allocate( 4 );
            const auto second = f.allocate( 4 );

            SYMSALA_CHECK_EQUAL( second.base, first.base + first.size );

            f.invalid_free( first.base + first.size - 1 );

            SYMSALA_CHECK( !f.ledger.deallocate( first.base + first.size ) );
            SYMSALA_CHECK( f.ledger.find( first.base )->live );
            SYMSALA_CHECK( !f.ledger.find( second.base )->live );
            SYMSALA_CHECK( !f.ledger.check_access( first.base, first.size, mem::AccessKind::Read ) );

            f.invalid_free( second.base );
            f.invalid_free( second.base + second.size );
            f.fault( second.base, 1, mem::AccessKind::Read, mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "retiring_a_scope_does_not_poison_future_allocations", [ = ]
        {
            AllocatorFixture f( bits );
            const auto scope = std::numeric_limits< mem::ScopeId >::max();
            f.ledger.retire_scope( scope );
            const auto old = f.allocate( 4, mem::StorageDuration::Stack, scope );

            SYMSALA_CHECK( !f.ledger.check_access( old.base, 4, mem::AccessKind::Read ) );

            f.ledger.retire_scope( scope );
            const auto fresh = f.allocate( 4, mem::StorageDuration::Stack, scope );
            const auto heap = f.allocate( 4, mem::StorageDuration::Heap, scope );
            const auto global = f.allocate( 4, mem::StorageDuration::Global, scope );

            f.fault( old.base, 1, mem::AccessKind::Read, mem::FaultKind::UseAfterLifetime );

            SYMSALA_CHECK( !f.ledger.check_access( fresh.base, 4, mem::AccessKind::Read ) );

            f.ledger.retire_scope( scope );
            f.invalid_free( fresh.base );
            f.fault( fresh.base, 1, mem::AccessKind::Read, mem::FaultKind::UseAfterLifetime );

            SYMSALA_CHECK( f.ledger.find( heap.base )->live );
            SYMSALA_CHECK( f.ledger.find( global.base )->live );
        } );

        subtest( prefix + "neither_read_nor_write_permission", [ = ]
        {
            AllocatorFixture f( bits );
            const auto blocked = f.allocate( 4, mem::StorageDuration::Heap, {}, 1,
                mem::Permissions{ .read = false, .write = false } );

            f.fault( blocked.base, 4, mem::AccessKind::Read, mem::FaultKind::PermissionDenied );
            f.fault( blocked.base, 4, mem::AccessKind::Write, mem::FaultKind::PermissionDenied );

            SYMSALA_CHECK( !f.ledger.deallocate( blocked.base ) );

            f.fault( blocked.base, 4, mem::AccessKind::Read, mem::FaultKind::UseAfterLifetime );
            f.fault( blocked.base, 4, mem::AccessKind::Write, mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "copy_assignment_replaces_history_without_sharing_mutations", [ = ]
        {
            AllocatorFixture f( bits );
            const auto heap = f.allocate( 4 );
            const auto stack = f.allocate( 4, mem::StorageDuration::Stack, 3 );

            mem::Allocator child;
            child.allocate( f.layout, mem::AllocRequest{}, 99 );
            child = f.ledger;

            SYMSALA_CHECK_EQUAL( child.size(), 2u );
            SYMSALA_CHECK( !child.find( 99 ) );

            f.ledger.deallocate( heap.base );
            f.ledger.retire_scope( 3 );

            SYMSALA_CHECK( child.find( heap.base )->live );
            SYMSALA_CHECK( child.find( stack.base )->live );

            const auto result = child.allocate( f.layout, mem::AllocRequest{}, 1 );
            const auto *allocation = std::get_if< mem::Allocator::Allocation >( &result );

            SYMSALA_CHECK( allocation );
            SYMSALA_CHECK_EQUAL( allocation->id, 3u );
            SYMSALA_CHECK_EQUAL( allocation->base, stack.base + stack.size );
            SYMSALA_CHECK_EQUAL( f.ledger.size(), 2u );
        } );

        subtest( prefix + "lookup_survives_many_insertions_and_retirements", [ = ]
        {
            AllocatorFixture f( bits );
            std::vector< mem::Allocator::Allocation > allocations;
            u64 next_address = 1;

            for ( u64 i = 0; i < 513; ++i )
            {
                const u64 alignment = u64( 1 ) << ( i % 5 );
                const u64 size = i % 17;
                const auto allocation = f.allocate( size, mem::StorageDuration::Heap, {}, alignment );
                const u64 remainder = next_address % alignment;
                const u64 padding = remainder == 0 ? 0 : alignment - remainder;

                SYMSALA_CHECK_EQUAL( allocation.base, next_address + padding );
                SYMSALA_CHECK_EQUAL( allocation.id, i + 1 );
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
                SYMSALA_CHECK_EQUAL( found->id, allocation.id );
                SYMSALA_CHECK_EQUAL( found->size, allocation.size );
                SYMSALA_CHECK_EQUAL( found->live, i % 2 != 0 );

                if ( allocation.size )
                {
                    const auto *last = f.ledger.find( allocation.base + allocation.size - 1 );
                    SYMSALA_CHECK( last );
                    SYMSALA_CHECK_EQUAL( last->id, allocation.id );
                }
            }

            SYMSALA_CHECK_EQUAL( f.ledger.size(), allocations.size() );
            SYMSALA_CHECK( !f.ledger.find( next_address ) );
        } );

        subtest( prefix + "memory_operations_use_the_allocator", [ = ]
        {
            smt::Context owner( smt::ProviderKind::Z3 );
            auto &ctx = owner.terms();
            mem::Memory memory( ctx, TargetLayout{ .ptr_bits = bits } );
            auto state = memory.initial();
            mem::AllocRequest request{ .size = ctx.bv_val( 4, bits ),
                .duration = mem::StorageDuration::Stack, .scope = 3,
                .contents = mem::InitialContents::Zero };

            auto allocated = memory.allocate( std::move( state ), request );
            using SuccessAlloc = mem::Success< mem::State, mem::Allocation >;
            auto *success = std::get_if< SuccessAlloc >( &allocated.first.result );

            SYMSALA_CHECK( success );
            const auto pointer = success->value.base;
            state = std::move( success->state );

            auto child = memory.fork( state );
            mem::memory_data( child ).allocator.retire_scope( 3 );
            mem::LoadSpec spec{ .access = {
                .value_bits = 32, .byte_extent = 4 },
                .enable = ctx.bool_val( true ) };
            const auto retired = memory.load( std::move( child ), pointer, spec );
            const auto *fault = std::get_if< mem::Fault >( &retired.first.result );

            SYMSALA_CHECK( fault );
            SYMSALA_CHECK_EQUAL( fault->kind, mem::FaultKind::UseAfterLifetime );

            const auto live = memory.load( std::move( state ), pointer, spec );

            using SuccessLoad = mem::Success< mem::State, Expr >;
            SYMSALA_CHECK( ( std::holds_alternative< SuccessLoad >( live.first.result ) ) );
        } );
    }
}

} // namespace sala::sym::test
