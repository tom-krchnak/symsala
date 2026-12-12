#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/symbolic_bulk.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( exact_prefix_and_growth )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto old = f.allocate( 8, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto symbolic_byte = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
        f.store( old, f.ctx.bv_val( 17, 8 ) );
        f.store( f.offset( old, 2 ), symbolic_byte );
        const auto before = f.memory.fork( f.state );
        const auto size = f.ctx.fresh( "size", f.ctx.bv_sort( 128 ) );
        const auto capacity = zext( f.pointer( f.memory.layout().max() - 8 ), 128 - bits );
        const auto empty = size == f.ctx.bv_zero( 128 );

        const auto step = f.memory.reallocate( f.memory.fork( f.state ), old, size );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = ule( size, capacity ),
        } );
        f.check_equivalent( {
            .actual = f.incomplete_guard( step, mem::IncompleteKind::ResourceLimit ),
            .expected = ugt( size, capacity ),
        } );
        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = replacement == f.pointer( 0 ),
                .expected = empty,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, old ),
                .expected = f.ctx.FALSE,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, replacement ),
                .expected = !empty,
            } );

            const std::array offset_cases = { 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u };

            for_subtests( combinations( offset_cases ),
                [ & ]( u64 offset )
            {
                const auto actual = f.byte_at( state, f.offset( replacement, offset ) );
                const auto source = f.byte_at( before, f.offset( old, offset ) );
                const auto preserved = f.ctx.bool_val( offset < 8 )
                    && ult( f.ctx.bv_val( offset, 128 ), size );
                const auto expected_init = preserved && source.initialized;

                f.check_equivalent( {
                    .actual = !empty && actual.initialized != expected_init,
                    .expected = f.ctx.FALSE,
                } );
                f.check_equivalent( {
                    .actual = !empty && preserved && actual.value != source.value,
                    .expected = f.ctx.FALSE,
                } );

                if ( offset < 8 )
                {
                    f.check_byte( {
                        .actual = f.byte_at( state, f.offset( old, offset ) ),
                        .expected = source,
                    } );
                }
            } );
        } );

        f.check_equivalent( {
            .actual = f.live_base( f.state, old ),
            .expected = f.ctx.TRUE,
        } );
        SYMSALA_CHECK( f.allocator().is_concrete() );
    } );
}

SYMSALA_TEST( promoted_baseline_is_shared_by_reallocation_outcomes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        // Keep a full non-heap chunk outside the modified heap tail.
        for ( u32 i = 0; i < 128; ++i )
        {
            f.allocate( 1, mem::StorageDuration::Global,
                mem::InitialContents::Uninitialized );
        }

        f.allocate( 2 );
        f.allocate( 2 );
        const auto before = f.memory.fork( f.state );

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), f.address(), f.extent() );

        const mem::SymbolicAllocator::Allocation *prefix = nullptr;
        u32 shared = 0;
        f.check_successes( step, [ & ]( const mem::State &state, const Expr & )
        {
            const auto &allocator = f.allocator( state );
            if ( allocator.is_concrete() )
                return;

            const auto *record = &allocator.symbolic().allocations().front();
            if ( !prefix )
                prefix = record;

            SYMSALA_CHECK_EQUAL( {
                .actual = record,
                .expected = prefix,
            } );

            ++shared;
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = shared,
            .expected = 5u,
        } );
        SYMSALA_CHECK( f.allocator( before ).is_concrete() );
    } );
}

SYMSALA_TEST( reallocation_targets_keep_independent_snapshots )
{
    const std::array sizes = { 0u, 3u };
    const std::array promoted_cases = { false, true };

    for_subtests( combinations( pointer_widths, sizes, promoted_cases ),
        [ & ]( u32 bits, u32 size, bool promoted )
    {
        SymbolicBulkFixture f( bits );
        const auto first = f.allocate( 2 );
        const auto second = f.allocate( 2 );

        f.store( first, f.ctx.bv_val( 17, 8 ) );
        f.store( second, f.ctx.bv_val( 34, 8 ) );
        if ( promoted )
            f.allocator().promote( f.ctx, f.memory.layout() );

        const auto sibling = f.memory.fork( f.state );
        const auto choose_first = f.ctx.fresh( "choose_first", f.ctx.bool_sort() );
        const auto pointer = ite( choose_first, first, second );

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), pointer, f.pointer( size ) );

        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = f.live_base( state, first ),
                .expected = !choose_first,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, second ),
                .expected = choose_first,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.allocator( state ).size(),
                .expected = size ? 3u : 2u,
            } );
            f.check_equivalent( {
                .actual = replacement,
                .expected = size ? f.offset( second, 2 ) : f.pointer( 0 ),
            } );

            if ( size )
            {
                f.check_byte( {
                    .actual = f.byte_at( state, replacement ),
                    .expected = { ite( choose_first, f.ctx.bv_val( 17, 8 ),
                        f.ctx.bv_val( 34, 8 ) ), f.ctx.TRUE },
                } );
            }
        } );

        for ( const auto &source : { f.state, sibling } )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.allocator( source ).is_symbolic(),
                .expected = promoted,
            } );
            f.check_equivalent( {
                .actual = f.live_base( source, first )
                    && f.live_base( source, second ),
                .expected = f.ctx.TRUE,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.read_concrete_le( source, first, 1 ),
                .expected = 17u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.read_concrete_le( source, second, 1 ),
                .expected = 34u,
            } );
        }
    } );
}

SYMSALA_TEST( allocation_sizes_and_bases )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto prefix_size = f.extent();
        const auto old_size = f.extent();
        f.path.push_back( ule( prefix_size, f.pointer( 4 ) ) );
        f.path.push_back( ule( old_size, f.pointer( 4 ) ) );
        f.allocate_symbolic( prefix_size );
        const auto old = f.install( f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = old_size,
                .contents = mem::InitialContents::Symbolic } ) ).base;
        const auto before = f.memory.fork( f.state );

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), old, f.pointer( 3 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = f.ctx.TRUE,
        } );
        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = f.live_base( state, old ),
                .expected = f.ctx.FALSE,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, replacement ),
                .expected = f.ctx.TRUE,
            } );

            const std::array offset_cases = { 0u, 1u, 2u, 3u, 4u };

            for_subtests( combinations( offset_cases ),
                [ & ]( u64 offset )
            {
                const auto actual = f.byte_at( state, f.offset( replacement, offset ) );
                const auto source = f.byte_at( before, f.offset( old, offset ) );
                const auto preserved = f.ctx.bool_val( offset < 3 )
                    && ult( f.pointer( offset ), old_size );
                f.check_equivalent( {
                    .actual = actual.initialized,
                    .expected = preserved,
                } );
                f.check_equivalent( {
                    .actual = preserved && actual.value != source.value,
                    .expected = f.ctx.FALSE,
                } );
            } );
        } );

        f.check_equivalent( {
            .actual = f.live_base( before, old ),
            .expected = f.ctx.TRUE,
        } );
    } );
}

SYMSALA_TEST( conditional_initializedness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto old = f.allocate( 2, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto choose_first = f.ctx.fresh( "choose_first", f.ctx.bool_sort() );
        const auto selected = ite( choose_first, old, f.offset( old, 1 ) );
        f.install( f.memory.store( f.memory.fork( f.state ), selected,
            f.ctx.bv_val( 17, 8 ), f.store_spec( 1 ) ) );
        const auto size = f.extent();
        f.path.push_back( size == f.pointer( 3 ) );

        const auto step = f.memory.reallocate( f.memory.fork( f.state ), old, size );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = f.ctx.TRUE,
        } );
        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_byte( {
                .actual = f.byte_at( state, replacement ),
                .expected = {
                    .value = ite( choose_first,
                        f.ctx.bv_val( 17, 8 ), f.ctx.bv_zero( 8 ) ),
                    .initialized = choose_first,
                },
            } );
            f.check_byte( {
                .actual = f.byte_at( state, f.offset( replacement, 1 ) ),
                .expected = {
                    .value = ite( choose_first,
                        f.ctx.bv_zero( 8 ), f.ctx.bv_val( 17, 8 ) ),
                    .initialized = !choose_first,
                },
            } );
            f.check_byte( {
                .actual = f.byte_at( state, f.offset( replacement, 2 ) ),
                .expected = f.byte( 0, false ),
            } );
        } );
        f.check_possible( choose_first );
        f.check_possible( !choose_first );
    } );
}

SYMSALA_TEST( unsigned_prefix_minimum )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto size = f.extent();
        f.path.push_back( size == bv_power_of_two( f.ctx, bits - 1, bits ) );
        const auto old = f.install( f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = size,
                .contents = mem::InitialContents::Zero } ) ).base;

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), old, f.pointer( 3 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = f.ctx.TRUE,
        } );

        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            const std::array offset_cases = { 0u, 1u, 2u, 3u, 4u };

            for_subtests( combinations( offset_cases ),
                [ & ]( u64 offset )
            {
                f.check_byte( {
                    .actual = f.byte_at( state, f.offset( replacement, offset ) ),
                    .expected = f.byte( 0, offset < 3 ),
                } );
            } );

            f.check_equivalent( {
                .actual = f.live_base( state, old ),
                .expected = f.ctx.FALSE,
            } );
        } );
    } );
}

SYMSALA_TEST( aliases_and_lifetimes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto first = f.allocate( 2 );
        const auto second = f.allocate( 2 );
        const auto empty_heap = f.allocate( 0 );
        const auto stack = f.allocate_stack( 1, 7 );
        const auto global = f.allocate( 1, mem::StorageDuration::Global );
        const auto dead = f.allocate( 1 );

        f.store( first, f.ctx.bv_val( 17, 8 ) );
        f.store( second, f.ctx.bv_val( 34, 8 ) );
        f.deallocate( dead );
        const auto release = f.ctx.fresh( "release", f.ctx.bool_sort() );
        f.install( f.memory.deallocate( f.memory.fork( f.state ),
            ite( release, first, f.pointer( 0 ) ) ) );

        const auto pointer = f.address();
        const auto eligible = pointer == f.pointer( 0 )
            || ( pointer == first && !release )
            || pointer == second || pointer == empty_heap;

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), pointer, f.pointer( 1 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = eligible,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::InvalidFree ),
            .expected = !eligible,
        } );

        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = f.live_base( state, first ),
                .expected = !release && pointer != first,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, second ),
                .expected = pointer != second,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, empty_heap ),
                .expected = pointer != empty_heap,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, stack ) && f.live_base( state, global ),
                .expected = f.ctx.TRUE,
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, dead ),
                .expected = f.ctx.FALSE,
            } );
            f.check_byte( {
                .actual = f.byte_at( state, replacement ),
                .expected = {
                    .value = ite( pointer == first, f.ctx.bv_val( 17, 8 ),
                        ite( pointer == second, f.ctx.bv_val( 34, 8 ), f.ctx.bv_zero( 8 ) ) ),
                    .initialized = pointer == first || pointer == second,
                },
            } );
        } );

        f.check_equivalent( {
            .actual = f.live_base( f.state, first ),
            .expected = !release,
        } );
    } );
}

SYMSALA_TEST( zero_size_at_capacity )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto old = f.allocate( f.memory.layout().max(),
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto pointer = f.address();
        const auto eligible = pointer == f.pointer( 0 ) || pointer == old;

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), pointer, f.ctx.bv_zero( 128 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = eligible,
        } );
        f.check_equivalent( {
            .actual = f.incomplete_guard( step, mem::IncompleteKind::ResourceLimit ),
            .expected = f.ctx.FALSE,
        } );

        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = replacement,
                .expected = f.pointer( 0 ),
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, old ),
                .expected = pointer != old,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.allocator( state ).size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK( f.storage( state ).is_pages() );
        } );

        f.check_equivalent( {
            .actual = f.live_base( f.state, old ),
            .expected = f.ctx.TRUE,
        } );
    } );
}

SYMSALA_TEST( null_source )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto old = f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto size = f.ctx.fresh( "size", f.ctx.bv_sort( 8 ) );
        const auto empty = size == f.ctx.bv_zero( 8 );

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), f.pointer( 0 ), size );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = empty,
        } );
        f.check_equivalent( {
            .actual = f.incomplete_guard( step, mem::IncompleteKind::ResourceLimit ),
            .expected = !empty,
        } );

        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = replacement,
                .expected = f.pointer( 0 ),
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, old ),
                .expected = f.ctx.TRUE,
            } );
            SYMSALA_CHECK( f.allocator( state ).is_concrete() );
            SYMSALA_CHECK( f.storage( state ).is_pages() );
        } );

        SYMSALA_CHECK( f.allocator().is_concrete() );
    } );
}

SYMSALA_TEST( wide_extent_failure )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto old = f.allocate( 4 );
        f.store( old, f.ctx.bv_val( 41, 32 ) );
        const auto pointer = f.address();
        const auto size = bv_power_of_two( f.ctx, bits, 128 );
        const auto eligible = pointer == f.pointer( 0 ) || pointer == old;

        const auto step = f.memory.reallocate(
            std::move( f.state ), pointer, size );

        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = f.ctx.FALSE,
        } );
        f.check_equivalent( {
            .actual = f.incomplete_guard( step, mem::IncompleteKind::ResourceLimit ),
            .expected = eligible,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::InvalidFree ),
            .expected = !eligible,
        } );
        SYMSALA_CHECK( f.allocator().is_concrete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( old, 4 ).numeral_u64(),
            .expected = 41u,
        } );
    } );
}

SYMSALA_TEST( narrow_extent_capacity )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        f.allocate( f.memory.layout().max() - 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto old = f.allocate( 2, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        f.store( old, f.ctx.bv_val( 7, 8 ) );
        const auto size = f.ctx.fresh( "size", f.ctx.bv_sort( 8 ) );
        const auto nonempty = size != f.ctx.bv_zero( 8 );

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), old, size );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = ule( size, f.ctx.bv_val( 2, 8 ) ),
        } );
        f.check_equivalent( {
            .actual = f.incomplete_guard( step, mem::IncompleteKind::ResourceLimit ),
            .expected = ugt( size, f.ctx.bv_val( 2, 8 ) ),
        } );
        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            const auto first = f.byte_at( state, replacement );
            const auto second = f.byte_at( state, f.offset( replacement, 1 ) );

            f.check_equivalent( {
                .actual = nonempty && first.value != f.ctx.bv_val( 7, 8 ),
                .expected = f.ctx.FALSE,
            } );
            f.check_equivalent( {
                .actual = nonempty && !first.initialized,
                .expected = f.ctx.FALSE,
            } );
            f.check_equivalent( {
                .actual = nonempty && second.initialized,
                .expected = f.ctx.FALSE,
            } );
        } );
        f.check_equivalent( {
            .actual = f.live_base( f.state, old ),
            .expected = f.ctx.TRUE,
        } );
    } );
}

SYMSALA_TEST( internal_copy_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto size = f.extent();
        f.path.push_back( uge( size, f.pointer( 2 ) ) && ule( size, f.pointer( 4 ) ) );
        const auto old = f.install( f.memory.allocate( f.memory.fork( f.state ),
            mem::AllocRequest{ .size = size, .contents = mem::InitialContents::Zero,
                .permissions = { false, false } } ) ).base;

        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), old, f.pointer( 8 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = f.ctx.TRUE,
        } );
        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            const auto first = f.byte_at( state, replacement );
            const auto growth = f.byte_at( state, f.offset( replacement, 4 ) );

            f.check_byte( {
                .actual = first,
                .expected = f.byte( 0 ),
            } );
            f.check_equivalent( {
                .actual = growth.initialized,
                .expected = f.ctx.FALSE,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.allocator( state ).symbolic().allocations().back().permissions,
                .expected = mem::Permissions{ true, true },
            } );
        } );
    } );
}

SYMSALA_TEST( absent_allocation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        f.allocate( f.memory.layout().max() - 1, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto size = f.extent();
        f.allocator().promote( f.ctx, f.memory.layout() );
        const auto allocated = f.allocator().symbolic()
            .allocate( mem::AllocRequest{ .size = size } );
        SYMSALA_CHECK( allocated.has_value() );

        const auto old = allocated.value().base;
        const auto present = allocated.value().guard;
        const auto step = f.memory.reallocate(
            f.memory.fork( f.state ), old, f.pointer( 0 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = present,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::InvalidFree ),
            .expected = !present,
        } );
        f.check_successes( step, [ & ]( const mem::State &state, const Expr &replacement )
        {
            f.check_equivalent( {
                .actual = replacement,
                .expected = f.pointer( 0 ),
            } );
            f.check_equivalent( {
                .actual = f.live_base( state, old ),
                .expected = f.ctx.FALSE,
            } );
        } );
        f.check_equivalent( {
            .actual = f.allocator().symbolic().allocations().back().alive,
            .expected = f.ctx.TRUE,
        } );
    } );
}

} // namespace sala::sym::test
