#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/symbolic_bulk.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( symbolic_allocations_promotes_metadata_and_preserves_stored_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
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

        f.check_equivalent( {
            .actual = base,
            .expected = f.pointer( 8 ),
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator().kind(),
            .expected = mem::AllocatorKind::Symbolic,
        } );
        SYMSALA_CHECK( f.storage( f.state ).is_array() );
        SYMSALA_CHECK( f.allocator( sibling ).is_concrete() );
        SYMSALA_CHECK( f.storage( sibling ).is_pages() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator().size(),
            .expected = 4u,
        } );

        const auto &records = f.allocator().symbolic().allocations();

        f.check_equivalent( {
            .actual = records[ 3 ].size,
            .expected = size,
        } );
        f.check_equivalent( {
            .actual = records[ 3 ].present,
            .expected = f.path.back(),
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = records[ 3 ].id,
            .expected = 4u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( heap, 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            f.memory.fork( f.state ), dead, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        f.retire_scope( 17 );
        const auto use_after_lifetime_step_2 = f.memory.load(
            f.memory.fork( f.state ), stack, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        SYMSALA_CHECK( f.allocator( sibling )
            .find( *stack.numeral_u64() )->live );
    } );
}

SYMSALA_TEST( symbolic_allocations_symbolic_capacity_has_complementary_resource_failure )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        f.allocate( f.memory.layout().max() - 8,
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto size = f.extent();

        auto step = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = size } );

        f.check_partition( step );
        const auto fits = ule( size, f.pointer( 8 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = fits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( step[ 1 ].is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = step[ 1 ].incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );

        f.check_equivalent( {
            .actual = step[ 1 ].guard,
            .expected = !fits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.allocator().is_concrete() );

        const auto base = f.install( std::move( step ) ).base;

        f.check_equivalent( {
            .actual = base,
            .expected = f.pointer( f.memory.layout().max() - 7 ),
        } );
        f.check_possible( size == f.pointer( 8 ) );
        f.check_possible( size == f.pointer( 9 ), false );
    } );
}

SYMSALA_TEST( symbolic_allocations_zero_size_reserves_a_unique_address_and_exhaustion_never_wraps )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        f.allocate( f.memory.layout().max() - 1,
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto size = f.extent();
        const auto last = f.allocate_symbolic( size );

        f.check_equivalent( {
            .actual = last,
            .expected = f.pointer( f.memory.layout().max() ),
        } );

        auto next = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = f.pointer( 0 ) } );

        f.check_partition( next );
        f.check_possible( f.success_guard( next ), false );
        f.check_equivalent( {
            .actual = f.allocator().symbolic().cursor(),
            .expected = f.ctx.bv_val( f.memory.layout().max(), bits + 1 )
                + f.ctx.bv_one( bits + 1 ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_aligned_symbolic_placement_preserves_nonoverlap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        f.allocate_symbolic( size );
        const auto second = f.allocate_symbolic( f.pointer( 7 ), 16 );

        f.check_equivalent( {
            .actual = urem( second, f.pointer( 16 ) ),
            .expected = f.pointer( 0 ),
        } );

        const auto wide_size = zext( size, 1 );
        const auto reserved = ite( size == f.ctx.bv_zero( bits ),
            f.ctx.bv_one( bits + 1 ), wide_size );
        const auto first_end = f.ctx.bv_one( bits + 1 ) + reserved;

        f.check_equivalent( {
            .actual = uge( zext( second, 1 ), first_end ),
            .expected = f.ctx.bool_val( true ),
        } );
        f.check_equivalent( {
            .actual = second == f.memory.null_ptr(),
            .expected = f.ctx.bool_val( false ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_allocation_forks_have_path_local_cursors )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        f.allocate_symbolic( f.extent() );
        const auto before = f.allocator().symbolic().cursor();
        auto small = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = f.pointer( 3 ) } );

        auto large = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = f.pointer( 5 ) } );

        f.check_equivalent( {
            .actual = f.allocator().symbolic().cursor(),
            .expected = before,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = small[ 0 ].value().object,
            .expected = large[ 0 ].value().object,
        } );
        f.check_equivalent( {
            .actual = small[ 0 ].value().base,
            .expected = large[ 0 ].value().base,
        } );

        auto &small_alloc = f.allocator( small[ 0 ].state() ).symbolic();
        auto &large_alloc = f.allocator( large[ 0 ].state() ).symbolic();
        f.path.push_back( small[ 0 ].guard );
        f.path.push_back( large[ 0 ].guard );
        f.check_equivalent( {
            .actual = large_alloc.cursor() - small_alloc.cursor(),
            .expected = f.ctx.bv_val( 2, bits + 1 ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_symbolic_size_accesses_partition_empty_bounds_and_success )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        const auto base = f.allocate_symbolic( size );

        auto loaded = f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 1 ) );

        f.check_partition( loaded );

        const auto empty = size == f.ctx.bv_zero( bits );

        f.check_equivalent( {
            .actual = f.fault_guard( loaded, mem::FaultKind::InvalidAccess ),
            .expected = empty,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( loaded, mem::FaultKind::Uninitialized ),
            .expected = !empty,
        } );

        auto stored = f.memory.store( f.memory.fork( f.state ), base,
            f.ctx.bv_val( 0x1234, 16 ), f.store_spec( 2 ) );

        f.check_partition( stored );
        f.check_equivalent( {
            .actual = f.success_guard( stored ),
            .expected = uge( size, f.pointer( 2 ) ),
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( stored, mem::FaultKind::InvalidAccess ),
            .expected = empty,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( stored, mem::FaultKind::OutOfBounds ),
            .expected = size == f.ctx.bv_one( bits ),
        } );

        f.install( std::move( stored ) );

        auto roundtrip = f.memory.load(
            f.memory.fork( f.state ), base, f.load_spec( 2 ) );

        f.check_partition( roundtrip );
        f.check_equivalent( {
            .actual = f.success_guard( roundtrip ),
            .expected = f.ctx.bool_val( true ),
        } );
        f.check_equivalent( {
            .actual = roundtrip[ 0 ].value(),
            .expected = f.ctx.bv_val( 0x1234, 16 ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_conditional_access_does_not_fault_on_the_disabled_path )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        const auto base = f.allocate_symbolic( size );
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        auto spec = f.store_spec( 1 );
        spec.enable = enable;

        auto step = f.memory.store(
            f.memory.fork( f.state ), base, f.ctx.bv_val( 7, 8 ), spec );

        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = !enable || ( size != f.ctx.bv_zero( bits ) ),
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::InvalidAccess ),
            .expected = enable && ( size == f.ctx.bv_zero( bits ) ),
        } );
        SYMSALA_CHECK( f.storage( f.state ).read( 1 ).initialized.is_false() );
    } );
}

SYMSALA_TEST( symbolic_allocations_retired_symbolic_stack_ranges_preserve_empty_sentinels )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        const auto stack = f.allocate_symbolic( size, 1, mem::StorageDuration::Stack, 7 );
        auto sibling = f.memory.fork( f.state );
        f.retire_scope( 7 );

        auto loaded = f.memory.load(
            f.memory.fork( f.state ), stack, f.load_spec( 1 ) );

        f.check_partition( loaded );
        f.check_equivalent( {
            .actual = f.fault_guard( loaded, mem::FaultKind::UseAfterLifetime ),
            .expected = size != f.ctx.bv_zero( bits ),
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( loaded, mem::FaultKind::InvalidAccess ),
            .expected = size == f.ctx.bv_zero( bits ),
        } );
        f.check_equivalent( {
            .actual = f.allocator( sibling ).symbolic()
                .allocations()[ 0 ].alive,
            .expected = f.ctx.bool_val( true ),
        } );

        const auto next = f.allocate_symbolic( f.pointer( 1 ), 1,
            mem::StorageDuration::Stack, 7 );

        f.check_equivalent( {
            .actual = f.allocator().symbolic().allocations()[ 0 ].alive,
            .expected = f.ctx.bool_val( false ),
        } );
        f.check_equivalent( {
            .actual = f.allocator().symbolic().check_access( next, 1,
                mem::AccessKind::Read ).valid,
            .expected = f.ctx.bool_val( true ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_conditional_free_updates_liveness_without_mutating_siblings )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto first = f.allocate( 4 );
        const auto second = f.allocate( 4 );
        const auto choose = f.ctx.fresh( "choose", f.ctx.bool_sort() );
        const auto target = ite( choose, first, second );

        auto freed = f.memory.deallocate( f.memory.fork( f.state ), target );

        f.check_partition( freed );
        f.check_equivalent( {
            .actual = f.success_guard( freed ),
            .expected = f.ctx.bool_val( true ),
        } );

        f.install( std::move( freed ) );
        const auto &records = f.allocator().symbolic().allocations();

        f.check_equivalent( {
            .actual = records[ 0 ].alive,
            .expected = !choose,
        } );
        f.check_equivalent( {
            .actual = records[ 1 ].alive,
            .expected = choose,
        } );

        auto again = f.memory.deallocate( f.memory.fork( f.state ), first );

        f.check_partition( again );
        f.check_equivalent( {
            .actual = f.fault_guard( again, mem::FaultKind::InvalidFree ),
            .expected = choose,
        } );
        f.check_equivalent( {
            .actual = f.success_guard( again ),
            .expected = !choose,
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_disabled_loads_suppress_conditional_lifetime_faults )
{
    for_pointer_widths( [ & ]( u32 bits )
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

        f.check_equivalent( {
            .actual = f.fault_guard( step,
                mem::FaultKind::UseAfterLifetime ),
            .expected = failure,
        } );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = !failure,
        } );
        f.check_equivalent( {
            .actual = step[ 0 ].value(),
            .expected = ite( enable, f.ctx.bv_zero( 8 ), *spec.fallback ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_symbolic_free_rejects_interior_global_stack_and_dead_bases )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto heap = f.allocate( 4 );
        const auto global = f.allocate( 1, mem::StorageDuration::Global );
        const auto stack = f.allocate_stack( 1, 3 );
        const auto target = f.extent();

        auto step = f.memory.deallocate( f.memory.fork( f.state ), target );

        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = ( target == f.memory.null_ptr() ) || ( target == heap ),
        } );

        f.path.push_back( ( target == global ) || ( target == stack )
            || ( target == f.offset( heap, 1 ) ) );
        f.check_possible( f.success_guard( step ), false );
        f.check_equivalent( {
            .actual = f.ctx.bool_val( f.allocator( f.state )
                .find( *heap.numeral_u64() )->live ),
            .expected = f.ctx.bool_val( true ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_absent_allocations_are_not_reported_as_retired )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        f.allocate( f.memory.layout().max() - 2,
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto size = f.extent();
        auto step = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest
            {
                .size = size,
                .duration = mem::StorageDuration::Stack,
                .scope = 11
            } );
        const auto fit = step[ 0 ].guard;
        auto &allocator = f.allocator( step[ 0 ].state() ).symbolic();
        allocator.retire_scope( 11 );
        const auto &record = allocator.allocations().back();

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = record.present,
            .expected = fit,
        } );

        const auto access = allocator.check_access(
            record.base, 1, mem::AccessKind::Read );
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
        f.check_equivalent( {
            .actual = invalid,
            .expected = f.ctx.bool_val( true ),
        } );
        f.check_equivalent( {
            .actual = retired,
            .expected = f.ctx.bool_val( false ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_promotion_preserves_exhausted_native_cursor )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto original = f.allocate( f.memory.layout().max(),
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );

        auto step = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = f.extent() } );

        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( step[ 0 ].is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = step[ 0 ].incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK( step[ 0 ].guard.is_true() );
        SYMSALA_CHECK( f.allocator().find( *original.numeral_u64() )->live );
    } );
}

SYMSALA_TEST( symbolic_allocations_initialized_concrete_allocations_follow_symbolic_placement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        f.allocate_symbolic( f.extent() );
        for ( const auto contents : {
            mem::InitialContents::Zero, mem::InitialContents::Symbolic } )
        {
            const auto base = f.install( f.memory.allocate(
                f.memory.fork( f.state ), mem::AllocRequest
                {
                    .size = f.pointer( 2 ),
                    .contents = contents
                } ) ).base;

            auto &storage = f.storage( f.state );
            const auto first = storage.read( base );
            const auto second = storage.read( f.offset( base, 1 ) );

            f.check_equivalent( {
                .actual = first.initialized,
                .expected = f.ctx.bool_val( true ),
            } );
            f.check_equivalent( {
                .actual = second.initialized,
                .expected = f.ctx.bool_val( true ),
            } );

            if ( contents == mem::InitialContents::Zero )
            {
                f.check_equivalent( {
                    .actual = first.value,
                    .expected = f.ctx.bv_val( 0, 8 ),
                } );
                f.check_equivalent( {
                    .actual = second.value,
                    .expected = f.ctx.bv_val( 0, 8 ),
                } );
            }
            else
            {
                f.check_possible( first.value != second.value );
                f.check_equivalent( {
                    .actual = storage.read( base ).value,
                    .expected = first.value,
                } );
            }
        }
    } );
}

SYMSALA_TEST( symbolic_allocations_symbolic_initial_contents_exact_extent )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto contents : {
            mem::InitialContents::Uninitialized, mem::InitialContents::Zero,
            mem::InitialContents::Symbolic } )
        {
            const auto mode = std::to_string( static_cast< unsigned >( contents ) );
            subtest( "symbolic_initial_contents_exact_extent_" + mode, [ = ]
            {
                SymbolicBulkFixture f( bits );

                const auto neighbor = f.allocate( 2 );
                f.store( neighbor, f.ctx.bv_val( 0x1234, 16 ) );
                const auto before = f.memory.fork( f.state );
                const auto size = f.extent();

                auto step = f.memory.allocate( f.memory.fork( f.state ),
                    mem::AllocRequest
                    {
                        .size = size,
                        .alignment = 8,
                        .contents = contents,
                        .permissions = { true, false }
                    } );

                f.check_partition( step );
                const auto base = f.install( std::move( step ) ).base;
                const auto index = f.address();
                const auto actual = f.byte_at( f.state, index );
                const auto old = f.byte_at( before, index );
                const auto inside = uge( index, base )
                    && ult( zext( index, 1 ) - zext( base, 1 ), zext( size, 1 ) );
                const auto initialized = contents == mem::InitialContents::Uninitialized
                    ? old.initialized
                    : ite( inside, f.ctx.TRUE, old.initialized );

                f.check_equivalent( {
                    .actual = actual.initialized,
                    .expected = initialized,
                } );

                if ( contents == mem::InitialContents::Zero )
                {
                    f.check_equivalent( {
                        .actual = actual.value,
                        .expected = ite( inside, f.ctx.bv_zero( 8 ), old.value ),
                    } );
                }
                else
                {
                    f.check_equivalent( {
                        .actual = !inside && actual.value != old.value,
                        .expected = f.ctx.FALSE,
                    } );
                }

                auto loaded = f.memory.load(
                    f.memory.fork( f.state ), base, f.load_spec( 1 ) );

                f.check_partition( loaded );
                const auto nonempty = size != f.pointer( 0 );

                f.check_equivalent( {
                    .actual = f.success_guard( loaded ),
                    .expected = contents == mem::InitialContents::Uninitialized
                        ? f.ctx.FALSE
                        : nonempty,
                } );
                if ( contents == mem::InitialContents::Uninitialized )
                {
                    f.check_equivalent( {
                        .actual = f.fault_guard( loaded, mem::FaultKind::Uninitialized ),
                        .expected = nonempty,
                    } );
                }
                f.check_equivalent( {
                    .actual = f.fault_guard( loaded, mem::FaultKind::InvalidAccess ),
                    .expected = !nonempty,
                } );

                auto stored = f.memory.store( f.memory.fork( f.state ), base,
                    f.ctx.bv_zero( 8 ), f.store_spec( 1 ) );

                f.check_equivalent( {
                    .actual = f.fault_guard( stored, mem::FaultKind::PermissionDenied ),
                    .expected = nonempty,
                } );
                f.check_equivalent( {
                    .actual = f.byte_at( f.state, neighbor ).value,
                    .expected = f.ctx.bv_val( 0x34, 8 ),
                } );
                SYMSALA_CHECK( f.allocator( before ).is_concrete() );
                SYMSALA_CHECK( f.storage( before ).is_pages() );

                f.path.push_back( size == f.pointer( 0 ) );

                f.check_equivalent( {
                    .actual = f.byte_at( f.state, base ).initialized,
                    .expected = f.ctx.FALSE,
                } );
                f.check_equivalent( {
                    .actual = f.byte_at( f.state, f.offset( base, 1 ) ).initialized,
                    .expected = f.ctx.FALSE,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_allocations_initial_contents_capacity_and_last_address )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto contents : {
            mem::InitialContents::Uninitialized, mem::InitialContents::Zero,
            mem::InitialContents::Symbolic } )
        {
            const auto mode = std::to_string( static_cast< unsigned >( contents ) );

            subtest( "initial_contents_capacity_and_last_address_" + mode, [ = ]
            {
                SymbolicBulkFixture f( bits );

                f.allocate( f.memory.layout().max() - 1, mem::StorageDuration::Heap,
                    mem::InitialContents::Uninitialized );
                const auto before = f.memory.fork( f.state );
                const auto size = f.extent();

                auto step = f.memory.allocate( f.memory.fork( f.state ),
                    mem::AllocRequest{ .size = size, .contents = contents } );

                f.check_partition( step );
                f.check_equivalent( {
                    .actual = f.success_guard( step ),
                    .expected = ule( size, f.pointer( 1 ) ),
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = step.size(),
                    .expected = 2u,
                } );
                SYMSALA_CHECK( step[ 1 ].is_incomplete() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = step[ 1 ].incomplete().kind,
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );

                const auto last = f.install( std::move( step ) ).base;

                f.check_equivalent( {
                    .actual = last,
                    .expected = f.pointer( f.memory.layout().max() ),
                } );

                const auto expected = contents == mem::InitialContents::Uninitialized
                    ? f.ctx.FALSE
                    : size == f.pointer( 1 );

                f.check_equivalent( {
                    .actual = f.byte_at( f.state, last ).initialized,
                    .expected = expected,
                } );
                f.check_equivalent( {
                    .actual = f.byte_at( f.state, f.pointer( 0 ) ).initialized,
                    .expected = f.ctx.FALSE,
                } );
                f.check_equivalent( {
                    .actual = f.byte_at( before, last ).initialized,
                    .expected = f.ctx.FALSE,
                } );

                if ( contents == mem::InitialContents::Zero )
                {
                    f.check_equivalent( {
                        .actual = f.byte_at( f.state, last ).value,
                        .expected = f.ctx.bv_zero( 8 ),
                    } );
                }
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_allocations_initialized_symbolic_allocations_have_independent_fresh_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto size = f.extent();
        const auto request = mem::AllocRequest{ .size = size,
            .contents = mem::InitialContents::Symbolic };
        const auto original = f.memory.fork( f.state );

        const auto first = f.install( f.memory.allocate(
            f.memory.fork( original ), request ) ).base;
        const auto first_state = f.memory.fork( f.state );
        const auto second = f.install( f.memory.allocate(
            f.memory.fork( original ), request ) ).base;

        const auto a = f.byte_at( first_state, first ).value;
        const auto b = f.byte_at( first_state, f.offset( first, 1 ) ).value;
        const auto c = f.byte_at( f.state, second ).value;

        f.path.push_back( size == f.pointer( 2 ) );

        f.check_possible( a == f.ctx.bv_val( 17, 8 ) && b == f.ctx.bv_val( 42, 8 )
            && c == f.ctx.bv_val( 99, 8 ) );
        f.check_equivalent( {
            .actual = f.byte_at( first_state, first ).value,
            .expected = a,
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_initialized_symbolic_stack_lifetime_and_neighbor_placement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto size = f.extent();
        f.allocate_symbolic( f.extent() );
        const auto stack = f.install( f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = size, .duration = mem::StorageDuration::Stack,
                .scope = 7, .contents = mem::InitialContents::Zero } ) ).base;
        const auto neighbor = f.allocate_symbolic( f.pointer( 1 ) );

        f.check_equivalent( {
            .actual = f.byte_at( f.state, neighbor ).initialized,
            .expected = f.ctx.FALSE,
        } );

        const auto sibling = f.memory.fork( f.state );
        f.retire_scope( 7 );
        auto retired = f.memory.load(
            f.memory.fork( f.state ), stack, f.load_spec( 1 ) );
        auto alive = f.memory.load(
            f.memory.fork( sibling ), stack, f.load_spec( 1 ) );

        f.check_partition( retired );
        f.check_partition( alive );
        f.check_equivalent( {
            .actual = f.fault_guard( retired, mem::FaultKind::UseAfterLifetime ),
            .expected = size != f.pointer( 0 ),
        } );
        f.check_equivalent( {
            .actual = f.success_guard( alive ),
            .expected = size != f.pointer( 0 ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_preserve_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        const auto base = f.install( f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = size,
                .permissions = { .read = false, .write = true } } ) ).base;

        auto loaded = f.memory.load(
            f.memory.fork( f.state ), base, f.load_spec( 1 ) );

        f.check_partition( loaded );
        f.check_equivalent( {
            .actual = f.fault_guard( loaded, mem::FaultKind::PermissionDenied ),
            .expected = size != f.ctx.bv_zero( bits ),
        } );

        auto stored = f.memory.store( f.memory.fork( f.state ), base,
            f.ctx.bv_val( 7, 8 ), f.store_spec( 1 ) );

        f.check_partition( stored );
        f.check_equivalent( {
            .actual = f.success_guard( stored ),
            .expected = size != f.ctx.bv_zero( bits ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_zero_sized_symbolic_heap_blocks_can_be_freed )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        const auto base = f.allocate_symbolic( size );

        f.path.push_back( size == f.ctx.bv_zero( bits ) );

        auto freed = f.memory.deallocate( f.memory.fork( f.state ), base );

        f.check_partition( freed );
        f.check_equivalent( {
            .actual = f.success_guard( freed ),
            .expected = f.ctx.bool_val( true ),
        } );
        f.install( std::move( freed ) );

        auto again = f.memory.deallocate( f.memory.fork( f.state ), base );

        f.check_equivalent( {
            .actual = f.fault_guard( again, mem::FaultKind::InvalidFree ),
            .expected = f.ctx.bool_val( true ),
        } );
    } );
}

SYMSALA_TEST( symbolic_allocations_unsupported_requests_leave_the_source_state_unchanged )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicAllocatorFixture f( bits );

        const auto size = f.extent();
        for ( const auto alignment : { 0u, 3u } )
        {
            const auto unsupported_step = f.memory.allocate( f.memory.fork( f.state ),
                mem::AllocRequest{ .size = size, .alignment = alignment } );

            f.check_incomplete( {
                .step = unsupported_step,
                .expected = mem::IncompleteKind::Unsupported,
            } );
        }

        const auto unsupported_step_2 = f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = size, .duration = mem::StorageDuration::Stack } );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        SYMSALA_CHECK( f.allocator().is_concrete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator().size(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocate( 1 ).numeral_u64(),
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
