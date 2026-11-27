#include "framework.hpp"
#include "fixture/symbolic_pointer.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( symbolic_pointer_scalars )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "load_selects_all_valid_aliases_and_preserves_invalid_ones", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto a = f.allocate( 4 );
            const auto b = f.allocate( 4 );
            f.store( a, f.ctx.bv_val( 0x12345678, 32 ) );
            f.store( b, f.ctx.bv_val( 0x87654321, 32 ) );
            const auto pointer = f.address();
            auto step = f.memory.load( f.memory.fork( f.state ), pointer, f.load_spec( 4 ) );
            f.check_partition( step );
            f.equivalent( f.success_guard( step ), pointer == a || pointer == b );
            const auto allocated = f.inside( pointer, a, 4 ) || f.inside( pointer, b, 4 );
            f.equivalent( f.fault_guard( step, mem::FaultKind::InvalidAccess ), !allocated );
            f.equivalent( f.fault_guard( step, mem::FaultKind::OutOfBounds ),
                allocated && pointer != a && pointer != b );
            const auto value = f.install( std::move( step ) );
            f.equivalent( value, ite( pointer == a,
                f.ctx.bv_val( 0x12345678, 32 ), f.ctx.bv_val( 0x87654321, 32 ) ) );
            SYMSALA_CHECK( mem::memory_data( f.state ).storage.is_array() );
            SYMSALA_CHECK( f.allocator().is_concrete() );
        } );

        subtest( prefix + "symbolic_store_updates_exact_bytes_and_preserves_parent", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto base = f.allocate( 300 );
            const auto parent = f.memory.fork( f.state );
            const auto pointer = f.address();
            auto step = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 0x12345678, 32 ), f.store_spec( 4 ) );
            f.check_partition( step );
            f.equivalent( f.success_guard( step ),
                uge( pointer, base ) && ule( pointer, f.offset( base, 296 ) ) );
            f.install( std::move( step ) );
            const auto loaded = f.install( f.memory.load( f.memory.fork( f.state ),
                pointer, f.load_spec( 4 ) ) );
            f.equivalent( loaded, f.ctx.bv_val( 0x12345678, 32 ) );

            for ( u64 i = 254; i < 258; ++i )
            {
                const auto target = f.offset( base, i );
                auto expected = f.ctx.bv_zero( 8 );
                for ( u32 byte = 0; byte < 4; ++byte )
                    expected = ite( target == f.offset( pointer, byte ),
                        f.ctx.bv_val( ( 0x12345678u >> ( byte * 8 ) ) & 0xff, 8 ), expected );
                f.equivalent( f.peek( f.state, target, 1 ), expected );
                SYMSALA_CHECK_EQUAL( f.peek( parent, target, 1 ).numeral_u64(), 0u );
            }
            SYMSALA_CHECK( f.allocator().is_concrete() );
            SYMSALA_CHECK( mem::memory_data( parent ).storage.is_pages() );
        } );

        subtest( prefix + "initializedness_only_changes_at_the_selected_alias", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto base = f.allocate( 2, mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto choose = f.ctx.fresh( "choose_alias", f.ctx.bool_sort() );
            const auto pointer = ite( choose, base, f.offset( base, 1 ) );
            f.install( f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 127, 8 ), f.store_spec( 1 ) ) );
            const auto first = f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 1 ) );
            const auto second = f.memory.load( f.memory.fork( f.state ), f.offset( base, 1 ), f.load_spec( 1 ) );
            f.check_partition( first );
            f.check_partition( second );
            f.equivalent( f.success_guard( first ), choose );
            f.equivalent( f.fault_guard( first, mem::FaultKind::Uninitialized ), !choose );
            f.equivalent( f.success_guard( second ), !choose );
            f.equivalent( f.fault_guard( second, mem::FaultKind::Uninitialized ), choose );
        } );

        subtest( prefix + "permissions_and_retired_heap_and_stack_aliases", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto live = f.allocate( 4 );
            const auto dead_heap = f.allocate( 4 );
            const auto dead_stack = f.allocate_stack( 4, 17 );
            const auto write_only = f.protected_object( 4, { .read = false, .write = true } );
            const auto read_only = f.protected_object( 4, { .read = true, .write = false } );
            f.deallocate( dead_heap );
            f.retire_scope( 17 );
            const auto pointer = f.address();
            const auto load = f.memory.load( f.memory.fork( f.state ), pointer, f.load_spec( 1 ) );
            const auto store = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 8 ), f.store_spec( 1 ) );
            f.check_partition( load );
            f.check_partition( store );
            const auto retired = f.inside( pointer, dead_heap, 4 ) || f.inside( pointer, dead_stack, 4 );
            f.equivalent( f.fault_guard( load, mem::FaultKind::UseAfterLifetime ), retired );
            f.equivalent( f.fault_guard( store, mem::FaultKind::UseAfterLifetime ), retired );
            f.equivalent( f.fault_guard( load, mem::FaultKind::PermissionDenied ), f.inside( pointer, write_only, 4 ) );
            f.equivalent( f.fault_guard( store, mem::FaultKind::PermissionDenied ), f.inside( pointer, read_only, 4 ) );
            f.equivalent( f.success_guard( load ), f.inside( pointer, live, 4 ) || f.inside( pointer, read_only, 4 ) );
            f.equivalent( f.success_guard( store ), f.inside( pointer, live, 4 ) || f.inside( pointer, write_only, 4 ) );
        } );

        subtest( prefix + "symbolic_free_liveness_stays_correlated_with_pointer_aliases", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto a = f.allocate( 1 );
            const auto b = f.allocate( 1 );
            const auto choose = f.ctx.fresh( "free_first", f.ctx.bool_sort() );
            f.install( f.memory.deallocate( f.memory.fork( f.state ), ite( choose, a, b ) ) );
            const auto pointer = f.address();
            const auto step = f.memory.load( f.memory.fork( f.state ), pointer, f.load_spec( 1 ) );
            f.check_partition( step );
            f.equivalent( f.success_guard( step ), ( pointer == a && !choose ) || ( pointer == b && choose ) );
            f.equivalent( f.fault_guard( step, mem::FaultKind::UseAfterLifetime ),
                ( pointer == a && choose ) || ( pointer == b && !choose ) );
        } );

        subtest( prefix + "symbolic_alignment_has_disjoint_priority_over_other_faults", [ = ]
        {
            SymbolicPointerFixture f( bits );
            f.allocate( 16 );
            const auto pointer = f.address();
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.access.alignment = store_spec.access.alignment = 4;
            const auto load = f.memory.load( f.memory.fork( f.state ), pointer, load_spec );
            const auto store = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 32 ), store_spec );
            f.check_partition( load );
            f.check_partition( store );
            const auto misaligned = ( pointer & f.pointer( 3 ) ) != f.pointer( 0 );
            f.equivalent( f.fault_guard( load, mem::FaultKind::Misaligned ), misaligned );
            f.equivalent( f.fault_guard( store, mem::FaultKind::Misaligned ), misaligned );
            f.equivalent( f.success_guard( load ),
                pointer == f.pointer( 4 ) || pointer == f.pointer( 8 ) || pointer == f.pointer( 12 ) );
            f.possible( f.fault_guard( load, mem::FaultKind::OutOfBounds ) && pointer == f.pointer( 16 ) );
            f.possible( f.fault_guard( load, mem::FaultKind::InvalidAccess ) && pointer == f.pointer( 0 ) );
        } );

        subtest( prefix + "accesses_cannot_wrap_around_the_address_space", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto max = f.memory.layout().max();
            f.allocate( max, mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto pointer = f.address();
            const auto step = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 32 ), f.store_spec( 4 ) );
            f.check_partition( step );
            f.equivalent( f.success_guard( step ),
                pointer != f.pointer( 0 ) && ule( pointer, f.pointer( max - 3 ) ) );
            f.equivalent( f.fault_guard( step, mem::FaultKind::OutOfBounds ), ugt( pointer, f.pointer( max - 3 ) ) );
            f.equivalent( f.fault_guard( step, mem::FaultKind::InvalidAccess ), pointer == f.pointer( 0 ) );
        } );

        subtest( prefix + "disabled_symbolic_accesses_do_not_promote_or_mutate_storage", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto base = f.allocate( 4 );
            const auto pointer = f.address();
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.enable = store_spec.enable = f.ctx.FALSE;
            load_spec.fallback = f.ctx.bv_val( 42, 32 );
            auto loaded = f.memory.load( f.memory.fork( f.state ), pointer, load_spec );
            auto stored = f.memory.store( f.memory.fork( f.state ), pointer, f.ctx.bv_val( 7, 32 ), store_spec );
            SYMSALA_CHECK_EQUAL( loaded.size(), 1u );
            SYMSALA_CHECK_EQUAL( stored.size(), 1u );
            SYMSALA_CHECK_EQUAL( loaded[ 0 ].value().numeral_u64(), 42u );
            SYMSALA_CHECK( mem::memory_data( loaded[ 0 ].state() ).storage.is_pages() );
            SYMSALA_CHECK( mem::memory_data( stored[ 0 ].state() ).storage.is_pages() );
            SYMSALA_CHECK_EQUAL( f.peek( stored[ 0 ].state(), base, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "conditional_load_and_store_keep_disabled_and_fault_paths", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto base = f.allocate( 4 );
            const auto choose = f.ctx.fresh( "valid_alias", f.ctx.bool_sort() );
            const auto pointer = ite( choose, base, f.pointer( 0 ) );
            const auto enable = f.ctx.fresh( "enabled", f.ctx.bool_sort() );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.enable = store_spec.enable = enable;
            load_spec.fallback = f.ctx.bv_val( 42, 32 );
            auto loaded = f.memory.load( f.memory.fork( f.state ), pointer, load_spec );
            const auto stored = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 32 ), store_spec );
            f.check_partition( loaded );
            f.check_partition( stored );
            f.equivalent( f.fault_guard( loaded, mem::FaultKind::InvalidAccess ), enable && !choose );
            f.equivalent( f.fault_guard( stored, mem::FaultKind::InvalidAccess ), enable && !choose );
            f.equivalent( f.success_guard( loaded ), !enable || choose );
            f.equivalent( f.success_guard( stored ), !enable || choose );
            for ( u64 i = 0; i < stored.size(); ++i )
            {
                if ( !stored[ i ].is_success() )
                    continue;
                const auto value = f.peek( stored[ i ].state(), base, 4 );
                f.equivalent( stored[ i ].guard && ( value != ite( enable,
                    f.ctx.bv_val( 7, 32 ), f.ctx.bv_zero( 32 ) ) ), f.ctx.FALSE );
            }
            const auto value = f.install( std::move( loaded ) );
            f.equivalent( value, ite( enable, f.ctx.bv_zero( 32 ), f.ctx.bv_val( 42, 32 ) ) );
        } );

        subtest( prefix + "low_bit_symbolic_accesses_keep_byte_initialization", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto base = f.allocate( 2 );
            f.store( base, f.ctx.bv_val( 0x80, 8 ) );
            f.store( f.offset( base, 1 ), f.ctx.bv_val( 0x81, 8 ) );
            const auto choose = f.ctx.fresh( "bit_alias", f.ctx.bool_sort() );
            const auto pointer = ite( choose, base, f.offset( base, 1 ) );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );
            load_spec.access.value_bits = store_spec.access.value_bits = 1;
            load_spec.access.sub_byte = store_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
            const auto value = f.install( f.memory.load( f.memory.fork( f.state ), pointer, load_spec ) );
            f.equivalent( value, ite( choose, f.ctx.bv_zero( 1 ), f.ctx.bv_one( 1 ) ) );
            f.install( f.memory.store( f.memory.fork( f.state ), pointer, f.ctx.bv_one( 1 ), store_spec ) );
            f.equivalent( f.peek( f.state, base, 1 ), ite( choose, f.ctx.bv_val( 1, 8 ), f.ctx.bv_val( 0x80, 8 ) ) );
            f.equivalent( f.peek( f.state, f.offset( base, 1 ), 1 ),
                ite( choose, f.ctx.bv_val( 0x81, 8 ), f.ctx.bv_val( 1, 8 ) ) );
        } );

        subtest( prefix + "symbolic_allocation_sizes_keep_exact_bounds_and_zero_size_faults", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto size = f.extent();
            const auto base = f.allocate_symbolic( size );
            const auto pointer = f.address();
            const auto step = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 16 ), f.store_spec( 2 ) );
            f.check_partition( step );
            f.possible( f.success_guard( step ) && size == f.pointer( 0 ), false );
            f.possible( f.success_guard( step ) && size == f.pointer( 1 ), false );
            f.possible( f.success_guard( step ) && size == f.pointer( 2 ) && pointer == base );
            f.possible( f.fault_guard( step, mem::FaultKind::OutOfBounds )
                && size == f.pointer( 1 ) && pointer == base );
            f.possible( f.fault_guard( step, mem::FaultKind::InvalidAccess )
                && size == f.pointer( 0 ) && pointer == base );
        } );

        subtest( prefix + "symbolic_allocation_bases_can_be_initialized_loaded_and_retired", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto size = f.extent();
            f.allocate_symbolic( size );
            const auto base = f.allocate_symbolic( f.pointer( 4 ) );
            SYMSALA_CHECK( !base.numeral_u64() );
            f.install( f.memory.store( f.memory.fork( f.state ), base,
                f.ctx.bv_val( 0x12345678, 32 ), f.store_spec( 4 ) ) );
            const auto value = f.install( f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 4 ) ) );
            f.equivalent( value, f.ctx.bv_val( 0x12345678, 32 ) );
            f.install( f.memory.deallocate( f.memory.fork( f.state ), base ) );
            const auto dead = f.memory.load( f.memory.fork( f.state ), base, f.load_spec( 4 ) );
            f.check_partition( dead );
            f.equivalent( f.fault_guard( dead, mem::FaultKind::UseAfterLifetime ), f.ctx.TRUE );
        } );

        subtest( prefix + "symbolic_scalar_storage_does_not_disable_concrete_bulk_or_realloc", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto source = f.allocate( 4 );
            const auto dest = f.allocate( 4 );
            const auto choose = f.ctx.fresh( "byte_alias", f.ctx.bool_sort() );
            const auto pointer = ite( choose, source, f.offset( source, 1 ) );
            f.install( f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 8 ), f.store_spec( 1 ) ) );
            f.copy( dest, source, 4 );
            f.equivalent( f.peek( f.state, dest, 4 ), f.peek( f.state, source, 4 ) );
            const auto moved = f.reallocate( dest, 8 );
            f.equivalent( f.peek( f.state, moved, 4 ), f.peek( f.state, source, 4 ) );
        } );
    }
}

} // namespace sala::sym::test
