#include "framework.hpp"
#include "fixture/memory.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( memory_access )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "error_results_preserve_the_guard", [ = ]
        {
            MemoryFixture f( bits );
            using Step = Memory::Step< Unit >;
            using ERR = mem::ErrorResultStep< Step >;

            const auto incomplete = ERR::Incomplete( f.ctx.bool_val( true ), "not implemented" );
            const auto fault = ERR::InvalidAccess( f.ctx.bool_val( true ), "invalid address" );
            const auto disabled = ERR::Incomplete( f.ctx.bool_val( false ), "disabled outcome" );

            f.incomplete( incomplete );
            f.fault( fault, mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK( disabled.first.guard.is_false() );
            SYMSALA_CHECK_EQUAL(
                std::get< mem::Incomplete >( disabled.first.result ).reason,
                "disabled outcome" );
        } );

        subtest( prefix + "little_endian_scalar_access_crosses_a_page", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 300, StorageDuration::Heap,
                InitialContents::Uninitialized );

            SYMSALA_CHECK_EQUAL( address.numeral_u64(), 1u );
            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );

            f.store( f.offset( address, 254 ), f.ctx.bv_val( 0x12345678, 32 ) );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 254 ), 4 ).numeral_u64(), 0x12345678u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 254 ), 1 ).numeral_u64(), 0x78u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 257 ), 1 ).numeral_u64(), 0x12u );
        } );

        subtest( prefix + "forked_scalar_writes_preserve_parent_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 300, StorageDuration::Heap,
                InitialContents::Uninitialized );
            const auto target = f.offset( address, 254 );
            f.store( target, f.ctx.bv_val( 0x12345678, 32 ) );
            auto child = f.memory.fork( f.state );

            MemoryFixture::accept( child, f.memory.store( std::move( child ), target,
                f.ctx.bv_val( 7, 32 ), f.store_spec( 4 ) ) );
            const auto value = MemoryFixture::accept( child,
                f.memory.load( std::move( child ), target, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 7u );
            SYMSALA_CHECK_EQUAL( f.load( target, 4 ).numeral_u64(), 0x12345678u );

            const auto symbolic = f.ctx.fresh( "parent_value", f.ctx.bv_sort( 32 ) );
            f.store( address, symbolic );

            SYMSALA_CHECK_EXPR( f.solvers, f.load( address, 4 ), symbolic );
            f.fault( f.memory.load( std::move( child ), address, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );
        } );

        subtest( prefix + "null_and_out_of_bounds_scalar_access", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 300 );

            f.fault( f.memory.load( std::move( f.state ), f.pointer( 0 ), f.load_spec( 4 ) ),
                mem::FaultKind::InvalidAccess );
            f.fault( f.memory.load( std::move( f.state ),
                f.offset( address, 299 ), f.load_spec( 4 ) ),
                mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "symbolic_scalar_address_and_allocation_extent", [ = ]
        {
            MemoryFixture f( bits );
            const auto symbolic = f.ctx.fresh( "address", f.ctx.bv_sort( bits ) );

            f.incomplete( f.memory.load( std::move( f.state ), symbolic, f.load_spec( 4 ) ) );
            f.incomplete( f.memory.store( std::move( f.state ), symbolic,
                f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) ) );
            f.incomplete( f.memory.allocate( std::move( f.state ),
                AllocRequest{ .size = symbolic } ) );
        } );

        subtest( prefix + "misaligned_scalar_access", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.access.alignment = 4;
            store_spec.access.alignment = 4;

            f.fault( f.memory.load( std::move( f.state ), address, load_spec ),
                mem::FaultKind::Misaligned );
            f.fault( f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 1, 32 ), store_spec ), mem::FaultKind::Misaligned );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "big_endian_scalar_access_is_unsupported", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.access.byte_order = ByteOrder::Big;
            store_spec.access.byte_order = ByteOrder::Big;

            f.incomplete( f.memory.load( std::move( f.state ), address, load_spec ) );
            f.incomplete( f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 1, 32 ), store_spec ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_scalar_enable_selects_load_or_fallback", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.load_spec( 4 );
            spec.enable = enable;
            spec.fallback = f.ctx.bv_val( 42, 32 );
            const auto value = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), address, spec ) );

            SYMSALA_CHECK_EXPR( f.solvers, value,
                f.ctx.make( Expr::Op::Ite, enable, f.ctx.bv_val( 0, 32 ), *spec.fallback ) );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_scalar_store_splits_enabled_and_disabled_states", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.store_spec( 4 );
            spec.enable = enable;
            auto step = f.memory.store( f.memory.fork( f.state ), address,
                f.ctx.bv_val( 7, 32 ), spec );

            SYMSALA_CHECK_EQUAL( step.size(), 2u );
            SYMSALA_CHECK_EXPR( f.solvers, step[ 0 ].guard, enable );
            SYMSALA_CHECK_EXPR( f.solvers, step[ 1 ].guard,
                f.ctx.make( Expr::Op::Not, enable ) );

            auto &enabled = MemoryFixture::success( step, 0 );
            auto &disabled = MemoryFixture::success( step, 1 );
            const auto written = MemoryFixture::accept( enabled.state,
                f.memory.load( std::move( enabled.state ), address, f.load_spec( 4 ) ) );
            const auto unchanged = MemoryFixture::accept( disabled.state,
                f.memory.load( std::move( disabled.state ), address, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( written.numeral_u64(), 7u );
            SYMSALA_CHECK_EQUAL( unchanged.numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "disabled_scalar_access_does_not_touch_null", [ = ]
        {
            MemoryFixture f( bits );
            auto store_spec = f.store_spec( 4 );
            store_spec.enable = f.ctx.bool_val( false );
            MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ), f.pointer( 0 ),
                f.ctx.bv_val( 7, 32 ), store_spec ) );

            auto load_spec = f.load_spec( 4 );
            load_spec.enable = f.ctx.bool_val( false );
            load_spec.fallback = f.ctx.bv_val( 42, 32 );
            const auto value = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), f.pointer( 0 ), load_spec ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 42u );
        } );

        subtest( prefix + "low_bit_loads_and_stores_use_one_complete_byte", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 2 );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );
            load_spec.access.value_bits = 1;
            load_spec.access.sub_byte = SubBytePolicy::LowBit;
            store_spec.access.value_bits = 1;
            store_spec.access.sub_byte = SubBytePolicy::LowBit;

            for ( const auto byte : { 0xfeu, 0xffu } )
            {
                f.store( address, f.ctx.bv_val( byte, 8 ) );
                const auto value = MemoryFixture::accept( f.state,
                    f.memory.load( std::move( f.state ), address, load_spec ) );

                SYMSALA_CHECK_EQUAL( value.width(), 1u );
                SYMSALA_CHECK_EQUAL( value.numeral_u64(), byte & 1 );
            }

            f.store( f.offset( address, 1 ), f.ctx.bv_val( 0xab, 8 ) );

            for ( const auto bit : { 0u, 1u } )
            {
                MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ),
                    address, f.ctx.bv_val( bit, 1 ), store_spec ) );

                SYMSALA_CHECK_EQUAL( f.load( address, 1 ).numeral_u64(), bit );
                SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 1 ), 1 ).numeral_u64(), 0xabu );
            }
        } );

        subtest( prefix + "unsupported_sub_byte_layouts_do_not_mutate_memory", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 2 );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );

            for ( const auto width : { 1u, 2u, 7u, 8u, 9u } )
            {
                for ( const auto policy : { SubBytePolicy::ByteMultiple, SubBytePolicy::LowBit } )
                {
                    if ( ( width == 8 && policy == SubBytePolicy::ByteMultiple )
                            || ( width == 1 && policy == SubBytePolicy::LowBit ) )
                        continue;

                    load_spec.access.value_bits = width;
                    load_spec.access.sub_byte = policy;
                    store_spec.access.value_bits = width;
                    store_spec.access.sub_byte = policy;

                    f.incomplete( f.memory.load( std::move( f.state ), address, load_spec ) );
                    f.incomplete( f.memory.store( std::move( f.state ), address,
                        f.ctx.bv_val( 1, width ), store_spec ) );
                }
            }
            load_spec.access.value_bits = 1;
            load_spec.access.byte_extent = 2;
            load_spec.access.sub_byte = SubBytePolicy::LowBit;
            f.incomplete( f.memory.load( std::move( f.state ), address, load_spec ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 2 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "empty_scalar_accesses_are_faults", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 1 );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );

            for ( const auto empty_width : { false, true } )
            {
                load_spec.access.value_bits = empty_width ? 0 : 8;
                load_spec.access.byte_extent = empty_width ? 1 : 0;
                store_spec.access = load_spec.access;
                store_spec.access.kind = AccessKind::Write;

                f.fault( f.memory.load( std::move( f.state ), address, load_spec ),
                    mem::FaultKind::InvalidAccess );
                f.fault( f.memory.store( std::move( f.state ), address,
                    f.ctx.bv_val( 1, 8 ), store_spec ), mem::FaultKind::InvalidAccess );
            }

            SYMSALA_CHECK_EQUAL( f.load( address, 1 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "initial_contents_are_zero_or_stable_symbolic_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto zero = f.allocate( 4, StorageDuration::Heap, InitialContents::Zero );
            const auto symbolic = f.allocate( 4, StorageDuration::Heap, InitialContents::Symbolic );
            const auto first = f.load( symbolic, 4 );
            const auto second = f.load( symbolic, 4 );

            SYMSALA_CHECK_EQUAL( f.load( zero, 4 ).numeral_u64(), 0u );
            SYMSALA_CHECK( !first.is_numeral() );
            SYMSALA_CHECK_EXPR( f.solvers, first, second );
        } );

        subtest( prefix + "allocation_alignment_and_read_only_storage", [ = ]
        {
            MemoryFixture f( bits );
            AllocRequest request{ .size = f.pointer( 4 ), .alignment = 16,
                .contents = InitialContents::Zero, .permissions = { .write = false } };
            const auto address = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;

            SYMSALA_CHECK_EQUAL( *address.numeral_u64() % 16, 0u );
            f.fault( f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) ),
                mem::FaultKind::PermissionDenied );
            f.incomplete( f.memory.allocate( std::move( f.state ),
                AllocRequest{ .size = f.pointer( 4 ), .alignment = 3 } ) );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "zero_size_storage_is_inaccessible", [ = ]
        {
            MemoryFixture f( bits );
            const auto empty = f.allocate( 0 );

            f.fault( f.memory.load( std::move( f.state ), empty, f.load_spec( 1 ) ),
                mem::FaultKind::InvalidAccess );
        } );

        subtest( prefix + "allocation_exhaustion_reports_a_resource_limit", [ = ]
        {
            MemoryFixture f( bits );
            f.allocate( f.memory.layout().max(), StorageDuration::Heap,
                InitialContents::Uninitialized );
            const auto result = f.memory.allocate( std::move( f.state ),
                AllocRequest{ .size = f.pointer( 1 ) } );
            const auto *error = std::get_if< mem::Incomplete >( &result.first.result );

            SYMSALA_CHECK( error );
            SYMSALA_CHECK( result.first.guard.is_true() );
            SYMSALA_CHECK_EQUAL( error->kind, mem::IncompleteReason::ResourceLimit );
        } );
    }
}

} // namespace sala::sym::test
