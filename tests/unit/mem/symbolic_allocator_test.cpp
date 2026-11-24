#include "framework.hpp"
#include "fixture/symbolic_allocator.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( symbolic_allocations )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + "_";

        subtest( prefix + "promotes_metadata_and_preserves_stored_bytes", [ = ]
        {
            SymbolicAllocatorFixture f( bits );
            const auto heap = f.allocate( 4 );
            const auto dead = f.allocate( 1 );
            const auto stack = f.allocate_stack( 2, 17 );
            f.deallocate( dead );
            f.store( heap, f.ctx.bv_val( 0x12345678, 32 ) );

            auto sibling = f.memory.fork( f.state );
            const auto size = f.extent();
            const auto base = f.allocate_symbolic( size );
            f.equivalent( base, f.pointer( 8 ) );

            SYMSALA_CHECK_EQUAL( f.allocator().kind(), mem::AllocatorKind::Symbolic );
            SYMSALA_CHECK( mem::memory_data( f.state ).storage.is_array() );
            SYMSALA_CHECK( mem::memory_data( sibling ).allocator.is_concrete() );
            SYMSALA_CHECK( mem::memory_data( sibling ).storage.is_pages() );
            SYMSALA_CHECK_EQUAL( f.allocator().size(), 4u );

            const auto &records = f.allocator().symbolic().allocations();
            f.equivalent( records[ 3 ].size, size );
            f.equivalent( records[ 3 ].present, f.path.back() );

            SYMSALA_CHECK_EQUAL( records[ 3 ].id, 4u );
            SYMSALA_CHECK_EQUAL( f.load( heap, 4 ).numeral_u64(), 0x12345678u );

            f.fault( f.memory.load( f.memory.fork( f.state ), dead, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.retire_scope( 17 );
            f.fault( f.memory.load( f.memory.fork( f.state ), stack, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );

            SYMSALA_CHECK( mem::memory_data( sibling ).allocator
                .find( *stack.numeral_u64() )->live );
        } );

        subtest( prefix + "symbolic_capacity_has_complementary_resource_failure", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            f.allocate( f.memory.layout().max() - 8,
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto size = f.extent();
            auto step = f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = size } );
            f.check_partition( step );

            const auto fits = ule( size, f.pointer( 8 ) );
            f.equivalent( f.success_guard( step ), fits );
            SYMSALA_CHECK_EQUAL( step.size(), 2u );
            SYMSALA_CHECK( step[ 1 ].is_incomplete() );
            SYMSALA_CHECK_EQUAL( step[ 1 ].incomplete().kind, mem::IncompleteKind::ResourceLimit );

            f.equivalent( step[ 1 ].guard, !fits );
            SYMSALA_CHECK_EQUAL( f.allocator().size(), 1u );
            SYMSALA_CHECK( f.allocator().is_concrete() );

            const auto base = f.install( std::move( step ) ).base;
            f.equivalent( base, f.pointer( f.memory.layout().max() - 7 ) );
            f.possible( size == f.pointer( 8 ) );
            f.possible( size == f.pointer( 9 ), false );
        } );

        subtest( prefix + "zero_size_reserves_a_unique_address_and_exhaustion_never_wraps", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            f.allocate( f.memory.layout().max() - 1,
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto size = f.extent();
            const auto last = f.allocate_symbolic( size );
            f.equivalent( last, f.pointer( f.memory.layout().max() ) );

            auto next = f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = f.pointer( 0 ) } );
            f.check_partition( next );
            f.possible( f.success_guard( next ), false );
            f.equivalent( f.allocator().symbolic().cursor(), f.ctx.bv_val(
                f.memory.layout().max(), bits + 1 ) + f.ctx.bv_one( bits + 1 ) );
        } );

        subtest( prefix + "aligned_symbolic_placement_preserves_nonoverlap", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto size = f.extent();
            f.allocate_symbolic( size );
            const auto second = f.allocate_symbolic( f.pointer( 7 ), 16 );
            f.equivalent( urem( second, f.pointer( 16 ) ), f.pointer( 0 ) );

            const auto wide_size = zext( size, 1 );
            const auto reserved = ite( size == f.ctx.bv_zero( bits ), f.ctx.bv_one( bits + 1 ), wide_size );
            const auto first_end = f.ctx.bv_one( bits + 1 ) + reserved;
            f.equivalent( uge( zext( second, 1 ), first_end ), f.ctx.bool_val( true ) );
            f.equivalent( second == f.memory.null_ptr(), f.ctx.bool_val( false ) );
        } );

        subtest( prefix + "allocation_forks_have_path_local_cursors", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            f.allocate_symbolic( f.extent() );
            const auto before = f.allocator().symbolic().cursor();
            auto small = f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = f.pointer( 3 ) } );
            auto large = f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = f.pointer( 5 ) } );
            f.equivalent( f.allocator().symbolic().cursor(), before );
            SYMSALA_CHECK_EQUAL( f.allocator().size(), 1u );
            SYMSALA_CHECK_EQUAL( small[ 0 ].value().object, large[ 0 ].value().object );
            f.equivalent( small[ 0 ].value().base, large[ 0 ].value().base );

            auto &small_alloc = mem::memory_data( small[ 0 ].state() ).allocator.symbolic();
            auto &large_alloc = mem::memory_data( large[ 0 ].state() ).allocator.symbolic();
            f.path.push_back( small[ 0 ].guard );
            f.path.push_back( large[ 0 ].guard );
            f.equivalent( large_alloc.cursor() - small_alloc.cursor(),
                f.ctx.bv_val( 2, bits + 1 ) );
        } );

        subtest( prefix + "symbolic_size_accesses_partition_empty_bounds_and_success", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto size = f.extent();
            const auto base = f.allocate_symbolic( size );
            auto loaded = f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 1 ) );
            f.check_partition( loaded );

            const auto empty = size == f.ctx.bv_zero( bits );
            f.equivalent( f.fault_guard( loaded, mem::FaultKind::InvalidAccess ), empty );
            f.equivalent( f.fault_guard( loaded, mem::FaultKind::Uninitialized ), !empty );

            auto stored = f.memory.store( f.memory.fork( f.state ), base,
                f.ctx.bv_val( 0x1234, 16 ), f.store_spec( 2 ) );
            f.check_partition( stored );
            f.equivalent( f.success_guard( stored ), uge( size, f.pointer( 2 ) ) );
            f.equivalent( f.fault_guard( stored, mem::FaultKind::InvalidAccess ), empty );
            f.equivalent( f.fault_guard( stored, mem::FaultKind::OutOfBounds ),
                size == f.ctx.bv_one( bits ) );

            f.install( std::move( stored ) );
            auto roundtrip = f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 2 ) );
            f.check_partition( roundtrip );
            f.equivalent( f.success_guard( roundtrip ), f.ctx.bool_val( true ) );
            f.equivalent( roundtrip[ 0 ].value(), f.ctx.bv_val( 0x1234, 16 ) );
        } );

        subtest( prefix + "conditional_access_does_not_fault_on_the_disabled_path", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto size = f.extent();
            const auto base = f.allocate_symbolic( size );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.store_spec( 1 );
            spec.enable = enable;
            auto step = f.memory.store( f.memory.fork( f.state ), base, f.ctx.bv_val( 7, 8 ), spec );

            f.check_partition( step );
            f.equivalent( f.success_guard( step ), !enable || ( size != f.ctx.bv_zero( bits ) ) );
            f.equivalent( f.fault_guard( step, mem::FaultKind::InvalidAccess ),
                enable && ( size == f.ctx.bv_zero( bits ) ) );
            SYMSALA_CHECK( mem::memory_data( f.state ).storage.read( 1 ).initialized.is_false() );
        } );

        subtest( prefix + "retired_symbolic_stack_ranges_preserve_empty_sentinels", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto size = f.extent();
            const auto stack = f.allocate_symbolic( size, 1, mem::StorageDuration::Stack, 7 );
            auto sibling = f.memory.fork( f.state );
            f.retire_scope( 7 );
            auto loaded = f.memory.load( f.memory.fork( f.state ), stack, f.load_spec( 1 ) );
            f.check_partition( loaded );
            f.equivalent( f.fault_guard( loaded, mem::FaultKind::UseAfterLifetime ),
                size != f.ctx.bv_zero( bits ) );
            f.equivalent( f.fault_guard( loaded, mem::FaultKind::InvalidAccess ),
                size == f.ctx.bv_zero( bits ) );
            f.equivalent( mem::memory_data( sibling ).allocator.symbolic()
                .allocations()[ 0 ].alive, f.ctx.bool_val( true ) );

            const auto next = f.allocate_symbolic( f.pointer( 1 ), 1,
                mem::StorageDuration::Stack, 7 );
            f.equivalent( f.allocator().symbolic().allocations()[ 0 ].alive,
                f.ctx.bool_val( false ) );
            f.equivalent( f.allocator().symbolic().check_access( next, 1,
                mem::AccessKind::Read ).valid, f.ctx.bool_val( true ) );
        } );

        subtest( prefix + "conditional_free_updates_liveness_without_mutating_siblings", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto first = f.allocate( 4 );
            const auto second = f.allocate( 4 );
            const auto choose = f.ctx.fresh( "choose", f.ctx.bool_sort() );
            const auto target = ite( choose, first, second );
            auto freed = f.memory.deallocate( f.memory.fork( f.state ), target );
            f.check_partition( freed );
            f.equivalent( f.success_guard( freed ), f.ctx.bool_val( true ) );

            f.install( std::move( freed ) );
            const auto &records = f.allocator().symbolic().allocations();
            f.equivalent( records[ 0 ].alive, !choose );
            f.equivalent( records[ 1 ].alive, choose );

            auto again = f.memory.deallocate( f.memory.fork( f.state ), first );
            f.check_partition( again );
            f.equivalent( f.fault_guard( again, mem::FaultKind::InvalidFree ), choose );
            f.equivalent( f.success_guard( again ), !choose );
        } );

        subtest( prefix + "disabled_loads_suppress_conditional_lifetime_faults", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto base = f.allocate( 1 );
            const auto retire = f.ctx.fresh( "retire", f.ctx.bool_sort() );
            const auto target = ite( retire, base, f.memory.null_ptr() );

            f.install( f.memory.deallocate( f.memory.fork( f.state ), target ) );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.load_spec( 1 );
            spec.enable = enable;
            spec.fallback = f.ctx.bv_val( 9, 8 );
            auto step = f.memory.load( f.memory.fork( f.state ), base, spec );
            f.check_partition( step );

            const auto failure = enable && retire;
            f.equivalent( f.fault_guard( step,
                mem::FaultKind::UseAfterLifetime ), failure );
            f.equivalent( f.success_guard( step ), !failure );
            f.equivalent( step[ 0 ].value(),
                ite( enable, f.ctx.bv_zero( 8 ), *spec.fallback ) );
        } );

        subtest( prefix + "symbolic_free_rejects_interior_global_stack_and_dead_bases", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto heap = f.allocate( 4 );
            const auto global = f.allocate( 1, mem::StorageDuration::Global );
            const auto stack = f.allocate_stack( 1, 3 );
            const auto target = f.extent();

            auto step = f.memory.deallocate( f.memory.fork( f.state ), target );
            f.check_partition( step );
            f.equivalent( f.success_guard( step ),
                ( target == f.memory.null_ptr() ) || ( target == heap ) );

            f.path.push_back( ( target == global ) || ( target == stack )
                || ( target == f.offset( heap, 1 ) ) );
            f.possible( f.success_guard( step ), false );
            f.equivalent( f.ctx.bool_val( mem::memory_data( f.state ).allocator
                .find( *heap.numeral_u64() )->live ), f.ctx.bool_val( true ) );
        } );

        subtest( prefix + "absent_allocations_are_not_reported_as_retired", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            f.allocate( f.memory.layout().max() - 2,
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto size = f.extent();
            auto step = f.memory.allocate( f.memory.fork( f.state ), mem::AllocRequest{
                .size = size, .duration = mem::StorageDuration::Stack, .scope = 11 } );
            const auto fit = step[ 0 ].guard;
            auto &allocator = mem::memory_data( step[ 0 ].state() ).allocator.symbolic();
            allocator.retire_scope( 11 );
            const auto &record = allocator.allocations().back();
            SYMSALA_CHECK_EXPR( f.solvers, record.present, fit );

            const auto access = allocator.check_access( record.base, 1, mem::AccessKind::Read );
            auto invalid = f.ctx.bool_val( false );
            auto retired = invalid;

            for ( const auto &fault : access.faults )
            {
                if ( fault.error.kind == mem::FaultKind::InvalidAccess )
                    invalid = invalid || fault.guard;
                if ( fault.error.kind == mem::FaultKind::UseAfterLifetime )
                    retired = retired || fault.guard;
            }

            f.path.push_back( !fit );
            f.equivalent( invalid, f.ctx.bool_val( true ) );
            f.equivalent( retired, f.ctx.bool_val( false ) );
        } );

        subtest( prefix + "promotion_preserves_exhausted_native_cursor", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto original = f.allocate( f.memory.layout().max(),
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            auto step = f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = f.extent() } );
            SYMSALA_CHECK_EQUAL( step.size(), 1u );
            SYMSALA_CHECK( step[ 0 ].is_incomplete() );
            SYMSALA_CHECK_EQUAL( step[ 0 ].incomplete().kind, mem::IncompleteKind::ResourceLimit );
            SYMSALA_CHECK( step[ 0 ].guard.is_true() );
            SYMSALA_CHECK( f.allocator().find( *original.numeral_u64() )->live );
        } );

        subtest( prefix + "initialized_concrete_allocations_follow_symbolic_placement", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            f.allocate_symbolic( f.extent() );
            for ( const auto contents : {
                mem::InitialContents::Zero, mem::InitialContents::Symbolic } )
            {
                const auto base = f.install( f.memory.allocate( f.memory.fork( f.state ),
                    mem::AllocRequest{ .size = f.pointer( 2 ), .contents = contents } ) ).base;
                auto &storage = mem::memory_data( f.state ).storage;
                const auto first = storage.read( base );
                const auto second = storage.read( f.offset( base, 1 ) );

                f.equivalent( first.initialized, f.ctx.bool_val( true ) );
                f.equivalent( second.initialized, f.ctx.bool_val( true ) );

                if ( contents == mem::InitialContents::Zero )
                {
                    f.equivalent( first.value, f.ctx.bv_val( 0, 8 ) );
                    f.equivalent( second.value, f.ctx.bv_val( 0, 8 ) );
                }
                else
                {
                    f.possible( first.value != second.value );
                    f.equivalent( storage.read( base ).value, first.value );
                }
            }
        } );

        subtest( prefix + "symbolic_allocations_preserve_permissions", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto size = f.extent();
            const auto base = f.install( f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = size,
                    .permissions = { .read = false, .write = true } } ) ).base;

            auto loaded = f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 1 ) );
            f.check_partition( loaded );
            f.equivalent( f.fault_guard( loaded, mem::FaultKind::PermissionDenied ),
                size != f.ctx.bv_zero( bits ) );

            auto stored = f.memory.store( f.memory.fork( f.state ), base,
                f.ctx.bv_val( 7, 8 ), f.store_spec( 1 ) );
            f.check_partition( stored );
            f.equivalent( f.success_guard( stored ),
                size != f.ctx.bv_zero( bits ) );
        } );

        subtest( prefix + "zero_sized_symbolic_heap_blocks_can_be_freed", [ = ]
        {
            SymbolicAllocatorFixture f( bits );
            const auto size = f.extent();
            const auto base = f.allocate_symbolic( size );

            f.path.push_back( size == f.ctx.bv_zero( bits ) );
            auto freed = f.memory.deallocate( f.memory.fork( f.state ), base );
            f.check_partition( freed );
            f.equivalent( f.success_guard( freed ), f.ctx.bool_val( true ) );
            f.install( std::move( freed ) );

            auto again = f.memory.deallocate( f.memory.fork( f.state ), base );
            f.equivalent( f.fault_guard( again, mem::FaultKind::InvalidFree ),
                f.ctx.bool_val( true ) );
        } );

        subtest( prefix + "unsupported_requests_leave_the_source_state_unchanged", [ = ]
        {
            SymbolicAllocatorFixture f( bits );

            const auto size = f.extent();
            for ( const auto alignment : { 0u, 3u } )
            {
                f.incomplete( f.memory.allocate( f.memory.fork( f.state ),
                    mem::AllocRequest{ .size = size, .alignment = alignment } ) );
            }

            f.incomplete( f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = size, .duration = mem::StorageDuration::Stack } ) );
            f.incomplete( f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = size, .contents = mem::InitialContents::Zero } ) );

            SYMSALA_CHECK( f.allocator().is_concrete() );
            SYMSALA_CHECK_EQUAL( f.allocator().size(), 0u );
            SYMSALA_CHECK_EQUAL( f.allocate( 1 ).numeral_u64(), 1u );
        } );
    }
}

} // namespace sala::sym::test
