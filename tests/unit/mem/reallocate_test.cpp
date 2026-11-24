#include "framework.hpp"
#include "fixture/memory.hpp"
#include "eval/fixture/evaluator.hpp"
#include "mem/storage.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( reallocate )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "null_pointer_allocates_uninitialized_heap_storage", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.reallocate( f.pointer( 0 ), 4 );
            const auto *allocation = mem::memory_data( f.state ).allocator.find(
                *address.numeral_u64() );

            SYMSALA_CHECK( allocation );
            SYMSALA_CHECK( allocation->live );
            SYMSALA_CHECK_EQUAL( allocation->duration, mem::StorageDuration::Heap );
            SYMSALA_CHECK_EQUAL( allocation->size, 4u );
            SYMSALA_CHECK_EQUAL( address.width(), bits );

            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );

            f.store( address, f.ctx.bv_val( 42, 32 ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 42u );

            f.deallocate( address );
        } );

        subtest( prefix + "null_pointer_and_zero_size_do_not_allocate", [ = ]
        {
            MemoryFixture f( bits );
            const auto result = f.reallocate( f.pointer( 0 ), 0 );

            SYMSALA_CHECK_EQUAL( result.numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( result.width(), bits );
            SYMSALA_CHECK_EQUAL( mem::memory_data( f.state ).allocator.size(), 0u );

            const auto first = f.allocate( 1 );
            SYMSALA_CHECK_EQUAL( first.numeral_u64(), 1u );
        } );

        subtest( prefix + "growth_preserves_prefix_and_leaves_tail_uninitialized", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            f.store( old, f.ctx.bv_val( 0x12345678, 32 ) );
            const auto fresh = f.reallocate( old, 8 );

            SYMSALA_CHECK( *fresh.numeral_u64() > *old.numeral_u64() );
            SYMSALA_CHECK_EQUAL( f.load( fresh, 4 ).numeral_u64(), 0x12345678u );

            f.fault( f.memory.load( std::move( f.state ), f.offset( fresh, 4 ),
                f.load_spec( 4 ) ), mem::FaultKind::Uninitialized );
            f.fault( f.memory.load( std::move( f.state ), old, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.deallocate( std::move( f.state ), old ),
                mem::FaultKind::InvalidFree );

            f.store( f.offset( fresh, 4 ), f.ctx.bv_val( 7, 32 ) );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( fresh, 4 ), 4 ).numeral_u64(), 7u );
        } );

        subtest( prefix + "shrink_copies_only_the_preserved_prefix", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 8 );
            const auto neighbor = f.allocate( 4 );
            f.store( old, f.ctx.bv_val( 0x8877665544332211ULL, 64 ) );
            f.store( neighbor, f.ctx.bv_val( 71, 32 ) );
            const auto fresh = f.reallocate( old, 4 );

            SYMSALA_CHECK_EQUAL( f.load( fresh, 4 ).numeral_u64(), 0x44332211u );
            SYMSALA_CHECK_EQUAL( f.load( neighbor, 4 ).numeral_u64(), 71u );

            f.fault( f.memory.load( std::move( f.state ), fresh, f.load_spec( 8 ) ),
                mem::FaultKind::OutOfBounds );
            f.fault( f.memory.load( std::move( f.state ), old, f.load_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "same_size_still_creates_a_new_allocation", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            f.store( old, f.ctx.bv_val( 17, 32 ) );
            const auto fresh = f.reallocate( old, 4 );

            SYMSALA_CHECK( fresh.numeral_u64() != old.numeral_u64() );
            SYMSALA_CHECK_EQUAL( f.load( fresh, 4 ).numeral_u64(), 17u );
            SYMSALA_CHECK_EQUAL( mem::memory_data( f.state ).allocator.size(), 2u );

            f.fault( f.memory.load( std::move( f.state ), old, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "realloc_preserves_symbolic_and_uninitialized_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 8, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto byte = f.ctx.fresh( "realloc_byte", f.ctx.bv_sort( 8 ) );
            f.store( f.offset( old, 1 ), byte );
            f.store( f.offset( old, 6 ), f.ctx.bv_val( 0xab, 8 ) );
            const auto fresh = f.reallocate( old, 12 );

            SYMSALA_CHECK_EXPR( f.solvers, f.load( f.offset( fresh, 1 ), 1 ), byte );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( fresh, 6 ), 1 ).numeral_u64(), 0xabu );
            for ( const auto offset : { 0u, 2u, 3u, 4u, 5u, 7u, 8u, 11u } )
            {
                f.fault( f.memory.load( std::move( f.state ),
                    f.offset( fresh, offset ), f.load_spec( 1 ) ),
                    mem::FaultKind::Uninitialized );
            }
        } );

        subtest( prefix + "symbolic_prefix_survives_multiple_resizes", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 8, mem::StorageDuration::Heap,
                mem::InitialContents::Symbolic );
            const auto expected = f.load( old, 8 );
            const auto larger = f.reallocate( old, 16 );
            const auto smaller = f.reallocate( larger, 8 );

            SYMSALA_CHECK_EXPR( f.solvers, f.load( smaller, 8 ), expected );

            f.fault( f.memory.load( std::move( f.state ), larger, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "realloc_preserves_bytes_across_page_boundaries", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 600 );
            f.fill( old, f.ctx.bv_val( 0xab, 8 ), 600 );
            f.store( f.offset( old, 254 ), f.ctx.bv_val( 0x12345678, 32 ) );
            f.store( f.offset( old, 599 ), f.ctx.bv_val( 0xcd, 8 ) );
            const auto larger = f.reallocate( old, 700 );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( larger, 254 ), 4 ).numeral_u64(),
                0x12345678u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( larger, 599 ), 1 ).numeral_u64(), 0xcdu );

            f.fault( f.memory.load( std::move( f.state ), f.offset( larger, 600 ),
                f.load_spec( 1 ) ), mem::FaultKind::Uninitialized );

            const auto smaller = f.reallocate( larger, 300 );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( smaller, 254 ), 4 ).numeral_u64(),
                0x12345678u );

            f.fault( f.memory.load( std::move( f.state ), f.offset( smaller, 299 ),
                f.load_spec( 2 ) ), mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "zero_size_heap_can_be_resized", [ = ]
        {
            MemoryFixture f( bits );
            const auto empty = f.allocate( 0 );
            const auto fresh = f.reallocate( empty, 4 );

            f.fault( f.memory.deallocate( std::move( f.state ), empty ),
                mem::FaultKind::InvalidFree );
            f.fault( f.memory.load( std::move( f.state ), fresh, f.load_spec( 1 ) ),
                mem::FaultKind::Uninitialized );
            const auto result = f.reallocate( fresh, 0 );

            SYMSALA_CHECK_EQUAL( result.numeral_u64(), 0u );

            f.fault( f.memory.reallocate( std::move( f.state ), fresh, f.pointer( 0 ) ),
                mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "zero_extent_retires_the_old_heap", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            const auto result = f.reallocate( old, 0 );

            SYMSALA_CHECK_EQUAL( result.numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( mem::memory_data( f.state ).allocator.size(), 1u );

            f.fault( f.memory.load( std::move( f.state ), old, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.deallocate( std::move( f.state ), old ),
                mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "invalid_pointer_is_rejected_even_for_zero_extent", [ = ]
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
                    f.fault( f.memory.reallocate( std::move( f.state ), pointer,
                        f.pointer( size ) ), mem::FaultKind::InvalidFree );
                }
            }

            SYMSALA_CHECK_EQUAL( f.load( old, 4 ).numeral_u64(), 99u );
            SYMSALA_CHECK_EQUAL( f.load( stack, 4 ).numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.load( global, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "freed_or_retired_pointer_cannot_be_reallocated", [ = ]
        {
            MemoryFixture f( bits );
            const auto heap = f.allocate( 4 );
            const auto stack = f.allocate_stack( 4, 9 );
            f.deallocate( heap );
            f.retire_scope( 9 );

            for ( const auto &pointer : { heap, stack } )
            {
                f.fault( f.memory.reallocate( std::move( f.state ), pointer,
                    f.pointer( 4 ) ), mem::FaultKind::InvalidFree );
            }
        } );

        subtest( prefix + "symbolic_pointer_or_extent_is_unsupported", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            const auto symbolic = f.ctx.fresh( "realloc_arg", f.ctx.bv_sort( bits ) );

            f.incomplete( f.memory.reallocate( std::move( f.state ), old, symbolic ) );
            f.incomplete( f.memory.reallocate( std::move( f.state ), symbolic, f.pointer( 4 ) ) );
            f.incomplete( f.memory.reallocate( std::move( f.state ), symbolic, f.pointer( 0 ) ) );
            f.incomplete( f.memory.reallocate( std::move( f.state ), f.pointer( 0 ), symbolic ) );

            SYMSALA_CHECK_EQUAL( f.load( old, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "malformed_and_foreign_realloc_arguments", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            const auto boolean = f.ctx.bool_val( false );
            const auto wrong_width = f.ctx.bv_val( *old.numeral_u64(), bits + 8 );

            f.incomplete( f.memory.reallocate( std::move( f.state ), boolean, f.pointer( 4 ) ) );
            f.incomplete( f.memory.reallocate( std::move( f.state ),
                wrong_width, f.pointer( 0 ) ) );
            f.incomplete( f.memory.reallocate( std::move( f.state ), old, boolean ) );

            SYMSALA_CHECK_THROWS_AS( f.memory.reallocate( std::move( f.state ),
                Expr{}, f.pointer( 0 ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.memory.reallocate( std::move( f.state ),
                old, Expr{} ), exc::Error );

            smt::Context other( smt::ProviderKind::Z3 );
            const auto foreign = other.terms().bv_val( 0, bits );

            SYMSALA_CHECK_THROWS_AS( f.memory.reallocate( std::move( f.state ),
                foreign, f.pointer( 0 ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.memory.reallocate( std::move( f.state ),
                old, foreign ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.load( old, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "failure_preserves_old_storage_even_when_shrinking", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            f.store( old, f.ctx.bv_val( 55, 32 ) );
            f.allocate( f.memory.layout().max() - 4, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );

            for ( const auto size : { 2u, 4u, 8u } )
            {
                f.incomplete( f.memory.reallocate( std::move( f.state ), old,
                    f.pointer( size ) ), mem::IncompleteReason::ResourceLimit );

                SYMSALA_CHECK_EQUAL( f.load( old, 4 ).numeral_u64(), 55u );
                SYMSALA_CHECK_EQUAL( mem::memory_data( f.state ).allocator.size(), 2u );
            }

            SYMSALA_CHECK_EQUAL( f.reallocate( old, 0 ).numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.reallocate( f.pointer( 0 ), 0 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "extent_is_not_narrowed_before_capacity_checks", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            const auto too_large = f.ctx.make( Expr::Op::Shl,
                f.ctx.bv_val( 1, 128 ), f.ctx.bv_val( bits, 128 ) );

            f.incomplete( f.memory.reallocate( std::move( f.state ), old, too_large ),
                mem::IncompleteReason::ResourceLimit );

            SYMSALA_CHECK_EQUAL( f.load( old, 4 ).numeral_u64(), 0u );

            const auto fresh = MemoryFixture::accept( f.state,
                f.memory.reallocate( std::move( f.state ), old, f.ctx.bv_val( 3, 128 ) ) );

            SYMSALA_CHECK_EQUAL( fresh.width(), bits );
            SYMSALA_CHECK_EQUAL( f.load( fresh, 1 ).numeral_u64(), 0u );

            f.fault( f.memory.load( std::move( f.state ), fresh, f.load_spec( 4 ) ),
                mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "failed_allocation_does_not_consume_ids_or_addresses", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 1 );
            f.store( old, f.ctx.bv_val( 0xab, 8 ) );

            f.incomplete( f.memory.reallocate( std::move( f.state ), old,
                f.pointer( f.memory.layout().max() ) ), mem::IncompleteReason::ResourceLimit );
            const auto fresh = f.reallocate( old, 2 );
            const auto *allocation = mem::memory_data( f.state ).allocator.find(
                *fresh.numeral_u64() );

            SYMSALA_CHECK( allocation );
            SYMSALA_CHECK_EQUAL( allocation->id, 2u );
            SYMSALA_CHECK_EQUAL( fresh.numeral_u64(), 2u );
            SYMSALA_CHECK_EQUAL( f.load( fresh, 1 ).numeral_u64(), 0xabu );

            f.fault( f.memory.load( std::move( f.state ), f.offset( fresh, 1 ),
                f.load_spec( 1 ) ), mem::FaultKind::Uninitialized );
        } );

        subtest( prefix + "realloc_at_last_address_can_free_without_allocating", [ = ]
        {
            MemoryFixture f( bits );
            f.allocate( f.memory.layout().max() - 1, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto last = f.allocate( 1 );
            f.store( last, f.ctx.bv_val( 0xab, 8 ) );

            SYMSALA_CHECK_EQUAL( last.numeral_u64(), f.memory.layout().max() );

            f.incomplete( f.memory.reallocate( std::move( f.state ), last,
                f.pointer( 1 ) ), mem::IncompleteReason::ResourceLimit );

            SYMSALA_CHECK_EQUAL( f.load( last, 1 ).numeral_u64(), 0xabu );
            SYMSALA_CHECK_EQUAL( f.reallocate( last, 0 ).numeral_u64(), 0u );

            f.fault( f.memory.load( std::move( f.state ), last, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "realloc_is_path_local", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            f.store( old, f.ctx.bv_val( 42, 32 ) );
            auto child = f.memory.fork( f.state );
            const auto fresh = MemoryFixture::accept( child,
                f.memory.reallocate( std::move( child ), old, f.pointer( 8 ) ) );

            f.fault( f.memory.load( std::move( child ), old, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );

            SYMSALA_CHECK_EQUAL( f.load( old, 4 ).numeral_u64(), 42u );

            f.fault( f.memory.deallocate( std::move( f.state ), fresh ),
                mem::FaultKind::InvalidFree );
            f.deallocate( old );
            const auto value = MemoryFixture::accept( child,
                f.memory.load( std::move( child ), fresh, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 42u );
        } );

        subtest( prefix + "many_reallocations_do_not_keep_invalid_metadata_pointers", [ = ]
        {
            MemoryFixture f( bits );
            auto address = f.allocate( 1 );
            f.store( address, f.ctx.bv_val( 42, 8 ) );

            for ( u64 i = 0; i < 257; ++i )
            {
                const auto old = address;
                address = f.reallocate( old, i % 16 + 1 );

                SYMSALA_CHECK_EQUAL( f.load( address, 1 ).numeral_u64(), 42u );

                f.fault( f.memory.load( std::move( f.state ), old, f.load_spec( 1 ) ),
                    mem::FaultKind::UseAfterLifetime );
            }

            SYMSALA_CHECK_EQUAL( mem::memory_data( f.state ).allocator.size(), 258u );
        } );

        subtest( prefix + "realloc_copies_internal_bytes_without_user_read_permission", [ = ]
        {
            MemoryFixture f( bits );
            mem::AllocRequest request{ .size = f.pointer( 4 ),
                .contents = mem::InitialContents::Zero,
                .permissions = { .read = false, .write = false } };
            const auto old = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            const auto fresh = f.reallocate( old, 8 );

            SYMSALA_CHECK_EQUAL( f.load( fresh, 4 ).numeral_u64(), 0u );

            f.store( fresh, f.ctx.bv_val( 71, 32 ) );

            SYMSALA_CHECK_EQUAL( f.load( fresh, 4 ).numeral_u64(), 71u );
        } );

        subtest( prefix + "MemoryAccess_realloc_does_not_rewrite_pointer_slots", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            const auto old = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.memory->store( *f.state, old, 4, f.value( 17, 32 ) );
            f.set_local( 0, old );
            const auto fresh = f.memory->reallocate( *f.state, old, f.value( 8, bits ) );

            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, fresh, 4 ).numeral_u64(), 17u );
            SYMSALA_CHECK_EXPR( f.solvers,
                f.memory->load( *f.state, f.local( 0 ), bits / 8 ), old );
            SYMSALA_CHECK_THROWS_AS( f.memory->load( *f.state, old, 4 ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );

        subtest( prefix + "MemoryAccess_failure_preserves_old_heap_and_frame", [ = ]
        {
            EvaluatorFixture f( { 4 }, {}, bits );
            f.set_local( 0, 29 );
            const auto old = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.memory->store( *f.state, old, 4, f.value( 41, 32 ) );
            const auto symbolic = f.ctx.fresh( "new_size", f.ctx.bv_sort( bits ) );

            SYMSALA_CHECK_THROWS_AS( f.memory->reallocate( *f.state,
                f.local( 0 ), f.value( 0, bits ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.memory->reallocate( *f.state,
                old, symbolic ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, old, 4 ).numeral_u64(), 41u );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, f.local( 0 ), 4 ).numeral_u64(), 29u );
            SYMSALA_CHECK_EQUAL( f.state->frames.size(), 1u );

            const auto used = *old.numeral_u64() + 3;
            f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( f.memory->layout().max() - used, bits ) } );

            SYMSALA_CHECK_THROWS_AS( f.memory->reallocate( *f.state,
                old, f.value( 8, bits ) ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, old, 4 ).numeral_u64(), 41u );
        } );
    }
}

} // namespace sala::sym::test
