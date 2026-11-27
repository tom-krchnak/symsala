#include "framework.hpp"
#include "fixture/array_storage.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( array_expressions )
{
    for ( const auto bits : { 32u, 64u } )
    {
        subtest( "array_sorts_and_select_store_" + std::to_string( bits ), [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto index = f.ctx.bv_sort( bits );
            const auto bytes = f.ctx.array_sort( index, f.ctx.bv_sort( 8 ) );
            const auto initialized = f.ctx.array_sort( index, f.ctx.bool_sort() );

            SYMSALA_CHECK_EQUAL( bytes.index_width(), bits );
            SYMSALA_CHECK_EQUAL( bytes.elem_kind(), Expr::Kind::BV );
            SYMSALA_CHECK_EQUAL( bytes.elem_width(), 8u );
            SYMSALA_CHECK_EQUAL( initialized.elem_kind(), Expr::Kind::Bool );

            const auto x = f.symbolic_pointer();
            const auto y = f.symbolic_pointer();
            const auto zero = f.ctx.const_array( index, f.ctx.bv_val( 0, 8 ) );
            const auto stored = f.ctx.array_store( zero, x, f.ctx.bv_val( 42, 8 ) );
            const auto expected = ite( x == y, f.ctx.bv_val( 42, 8 ), f.ctx.bv_zero( 8 ) );

            SYMSALA_CHECK_EXPR( f.solvers, f.ctx.array_select( stored, y ), expected );

            const auto flags = f.ctx.const_array( index, f.ctx.bool_val( false ) );
            const auto set = f.ctx.array_store( flags, x, f.ctx.bool_val( true ) );
            SYMSALA_CHECK_EXPR( f.solvers, f.ctx.array_select( set, y ), x == y );

            const auto fresh = f.ctx.fresh( "bytes", bytes );
            SYMSALA_CHECK( f.ctx.array_select( fresh, x ).is_bv() );

            const auto fresh_flags = f.ctx.fresh( "initialized", initialized );
            SYMSALA_CHECK( f.ctx.array_select( fresh_flags, x ).is_bool() );

            SYMSALA_CHECK_THROWS_AS( f.ctx.array_select( stored,
                f.ctx.bv_val( 0, 16 ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.ctx.array_store( stored,
                x, f.ctx.bool_val( true ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.ctx.array_store( stored,
                x, f.ctx.bv_val( 0, 16 ) ), exc::Error );

            smt::Context other( smt::ProviderKind::Z3 );
            const auto foreign = other.terms().bv_val( 0, bits );
            SYMSALA_CHECK_THROWS_AS( f.ctx.array_select( stored, foreign ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.ctx.const_array( index, foreign ), exc::Error );
        } );
    }
}

SYMSALA_TEST( exact_array_ranges )
{
    for ( const auto bits : { 32u, 64u } )
    {
        subtest( "symbolic_ranges_" + std::to_string( bits ), [ = ]
        {
            ArrayStorageFixture f( bits );
            auto &ctx = f.ctx;

            const auto start = f.symbolic_pointer();
            const auto length = ctx.fresh( "length", ctx.bv_sort( 8 ) );
            const auto index = f.symbolic_pointer();
            const auto zero = ctx.const_array( ctx.bv_sort( bits ), ctx.bv_zero( 8 ) );
            const auto filled = ctx.range_fill( zero, start, length, ctx.bv_val( 42, 8 ), 1 );
            const auto inside = uge( index, start )
                && ult( zext( index, 1 ) - zext( start, 1 ),
                    zext( length, bits + 1 - length.width() ) );
            SYMSALA_CHECK_EXPR( f.solvers, select( filled, index ),
                ite( inside, ctx.bv_val( 42, 8 ), ctx.bv_zero( 8 ) ) );

            const auto flags = ctx.const_array( ctx.bv_sort( bits ), ctx.FALSE );
            const auto set = ctx.range_fill( flags, start, length, ctx.TRUE );
            SYMSALA_CHECK_EXPR( f.solvers, select( set, index ), inside );

            const auto source = ctx.fresh( "source", zero.sort() );
            const auto src = f.symbolic_pointer();
            const auto copied = ctx.range_copy( zero, source, length, start, src, 0 );
            SYMSALA_CHECK_EXPR( f.solvers, select( copied, index ),
                ite( inside, select( source, src + ( index - start ) ), ctx.bv_zero( 8 ) ) );

            const auto copied_flags = ctx.range_copy( flags, set, length, start, start );
            SYMSALA_CHECK_EXPR( f.solvers, select( copied_flags, index ), inside );
            const auto wrapped_source = ctx.range_copy( zero, source, ctx.bv_val( 2, 8 ),
                ctx.bv_zero( bits ), ctx.bv_ones( bits ) );
            SYMSALA_CHECK_EXPR( f.solvers, select( wrapped_source, ctx.bv_val( 1, bits ) ),
                select( source, ctx.bv_zero( bits ) ) );

            const auto empty = ctx.range_fill( source, start, ctx.bv_zero( 128 ), ctx.bv_zero( 8 ) );
            SYMSALA_CHECK_EXPR( f.solvers, select( empty, index ), select( source, index ) );
            const auto empty_copy = ctx.range_copy( source, zero, ctx.bv_zero( 8 ), start, src );
            SYMSALA_CHECK_EXPR( f.solvers, select( empty_copy, index ), select( source, index ) );

            const auto huge = ctx.range_fill( zero, ctx.bv_val( 1, bits ),
                ctx.bv_ones( 128 ), ctx.bv_val( 7, 8 ) );
            SYMSALA_CHECK_EXPR( f.solvers, select( huge, index ),
                ite( index == ctx.bv_zero( bits ), ctx.bv_zero( 8 ), ctx.bv_val( 7, 8 ) ) );
            const auto end = ctx.range_fill( zero, ctx.bv_ones( bits ),
                ctx.bv_val( 2, 8 ), ctx.bv_val( 9, 8 ) );
            SYMSALA_CHECK_EXPR( f.solvers, select( end, ctx.bv_zero( bits ) ), ctx.bv_zero( 8 ) );
            SYMSALA_CHECK_EXPR( f.solvers, select( end, ctx.bv_ones( bits ) ), ctx.bv_val( 9, 8 ) );

            SYMSALA_CHECK_THROWS_AS( ctx.range_fill( zero, start, length, ctx.TRUE ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( ctx.range_fill( zero, ctx.bv_zero( 16 ), length,
                ctx.bv_zero( 8 ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( ctx.range_copy( zero,
                ctx.const_array( ctx.bv_sort( bits ), ctx.FALSE ), length, start, src ), exc::Error );

            smt::Context other( smt::ProviderKind::Z3 );
            SYMSALA_CHECK_THROWS_AS( ctx.range_copy( zero, source,
                other.terms().bv_zero( 8 ), start, src ), exc::Error );
        } );

        subtest( "range_storage_snapshot_" + std::to_string( bits ), [ = ]
        {
            ArrayStorageFixture f( bits );
            mem::ArrayStorage storage( f.ctx, bits );
            for ( u64 i = 0; i < 4; ++i )
                storage.write( f.pointer( i ), f.byte( 10 + i, i != 1 ) );

            const auto before = storage;
            storage.copy( f.pointer( 1 ), f.pointer( 0 ), f.ctx.bv_val( 3, 8 ) );
            f.check_byte( storage.read( f.pointer( 1 ) ), 10 );
            f.check_byte( storage.read( f.pointer( 2 ) ), 11, false );
            f.check_byte( storage.read( f.pointer( 3 ) ), 12 );
            f.check_byte( before.read( f.pointer( 3 ) ), 13 );
            storage.copy( 0, 1, 3 );
            f.check_byte( storage.read( f.pointer( 0 ) ), 10 );
            f.check_byte( storage.read( f.pointer( 1 ) ), 11, false );
            f.check_byte( storage.read( f.pointer( 2 ) ), 12 );

            const auto length = f.ctx.fresh( "fill_length", f.ctx.bv_sort( bits ) );
            storage.fill( f.pointer( 1 ), length, f.byte( 99, false ) );
            const auto changed = length != f.pointer( 0 );
            f.check_byte( storage.read( f.pointer( 1 ) ),
                ite( changed, f.ctx.bv_val( 99, 8 ), f.ctx.bv_val( 11, 8 ) ), f.ctx.FALSE );
            f.check_byte( storage.read( f.pointer( 0 ) ), 10 );

            const auto snapshot = storage;
            SYMSALA_CHECK_THROWS_AS( storage.fill( f.pointer( 0 ), length,
                { f.ctx.bv_val( 7, 8 ), f.ctx.bv_zero( 8 ) } ), exc::Error );
            f.check_byte( storage.read( f.pointer( 1 ) ), snapshot.read( f.pointer( 1 ) ).value,
                snapshot.read( f.pointer( 1 ) ).initialized );
        } );
    }
}

SYMSALA_TEST( storage_accessors )
{
    subtest( "byte_kinds_and_checked_payload_accessors", []
    {
        ArrayStorageFixture f( 64 );
        mem::Byte byte;
        SYMSALA_CHECK_EQUAL( byte.kind(), mem::ByteKind::Empty );
        SYMSALA_CHECK( byte.is_empty() );
        SYMSALA_CHECK( !byte.is_concrete() && !byte.is_symbolic() );
        SYMSALA_CHECK_THROWS_AS( byte.concrete(), exc::Error );
        SYMSALA_CHECK_THROWS_AS( byte.symbolic(), exc::Error );

        byte = u8( 255 );
        SYMSALA_CHECK_EQUAL( byte.kind(), mem::ByteKind::Concrete );
        SYMSALA_CHECK( byte.is_concrete() );
        SYMSALA_CHECK( !byte.is_empty() && !byte.is_symbolic() );
        SYMSALA_CHECK_EQUAL( byte.concrete(), 255u );
        SYMSALA_CHECK_THROWS_AS( byte.symbolic(), exc::Error );

        const auto value = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
        byte = value;
        SYMSALA_CHECK_EQUAL( byte.kind(), mem::ByteKind::Symbolic );
        SYMSALA_CHECK( byte.is_symbolic() );
        SYMSALA_CHECK( !byte.is_empty() && !byte.is_concrete() );
        SYMSALA_CHECK_EXPR( f.solvers, byte.symbolic(), value );
        SYMSALA_CHECK_THROWS_AS( byte.concrete(), exc::Error );

        const auto copy = byte;
        byte = mem::Byte{};
        SYMSALA_CHECK( byte.is_empty() );
        SYMSALA_CHECK_EXPR( f.solvers, copy.symbolic(), value );
        SYMSALA_CHECK_THROWS_AS( mem::Byte( f.ctx.bv_val( 0, 16 ) ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( mem::Byte( Expr{} ), exc::Error );
    } );

    for ( const auto bits : { 32u, 64u } )
    {
        subtest( "storage_kinds_and_checked_accessors_" + std::to_string( bits ), [ = ]
        {
            ArrayStorageFixture f( bits );
            auto &storage = f.storage();
            const auto &view = std::as_const( storage );
            SYMSALA_CHECK_EQUAL( storage.kind(), mem::ByteStorageKind::Pages );
            SYMSALA_CHECK( storage.is_pages() && !storage.is_array() );

            storage.pages().write( 4 ) = u8( 42 );
            SYMSALA_CHECK_EQUAL( view.pages().read( 4 ).concrete(), 42u );
            SYMSALA_CHECK_THROWS_AS( storage.array(), exc::Error );
            SYMSALA_CHECK_THROWS_AS( view.array(), exc::Error );

            storage.promote();
            SYMSALA_CHECK_EQUAL( storage.kind(), mem::ByteStorageKind::Array );
            SYMSALA_CHECK( storage.is_array() && !storage.is_pages() );

            f.check_byte( view.array().read( f.pointer( 4 ) ), 42 );
            storage.array().write( f.pointer( 5 ), f.byte( 63 ) );
            f.check_byte( storage.read( 5 ), 63 );
            SYMSALA_CHECK_THROWS_AS( storage.pages(), exc::Error );
            SYMSALA_CHECK_THROWS_AS( view.pages(), exc::Error );
        } );
    }
}

SYMSALA_TEST( array_storage )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + "_";

        subtest( prefix + "promotion_preserves_native_symbolic_and_absent_bytes", [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto last = f.memory.layout().max();
            const auto symbolic = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
            f.storage().write( 0, u8( 7 ) );
            f.storage().write( 255, symbolic );
            f.storage().write( 256, u8( 9 ) );
            f.storage().write( last, u8( 11 ) );
            f.storage().write( 512, mem::Byte{} );

            auto sibling = f.memory.fork( f.state );
            SYMSALA_CHECK( f.storage().is_pages() );

            f.promote();
            f.promote();
            f.check_byte( f.storage().read( 0 ), 7 );
            f.check_byte( f.storage().read( 255 ), symbolic, f.ctx.bool_val( true ) );
            f.check_byte( f.storage().read( 256 ), 9 );
            f.check_byte( f.storage().read( last ), 11 );
            f.check_byte( f.storage().read( 512 ), 0, false );
            f.check_byte( f.storage().read( 1024 ), 0, false );
            f.check_byte( f.storage().read( last - 1 ), 0, false );

            auto &pages = mem::memory_data( sibling ).storage;
            SYMSALA_CHECK( pages.is_pages() );

            f.storage().write( 255, u8( 17 ) );
            f.check_byte( pages.read( 255 ), symbolic, f.ctx.bool_val( true ) );
            pages.write( 256, u8( 19 ) );
            f.check_byte( f.storage().read( 256 ), 9 );
        } );

        subtest( prefix + "symbolic_read_promotes_but_simplified_concrete_read_does_not", [ = ]
        {
            ArrayStorageFixture f( bits );
            f.storage().write( 4, u8( 23 ) );
            f.check_byte( f.storage().read( f.offset( f.pointer( 3 ), 1 ) ), 23 );
            SYMSALA_CHECK( f.storage().is_pages() );

            const auto address = f.symbolic_pointer();
            const auto cell = f.storage().read( address );
            const auto aliases = address == f.pointer( 4 );
            f.check_byte( cell, ite( aliases, f.ctx.bv_val( 23, 8 ),
                f.ctx.bv_zero( 8 ) ), aliases );

            SYMSALA_CHECK( !f.storage().is_pages() );
        } );

        subtest( prefix + "symbolic_write_and_array_forks_have_independent_roots", [ = ]
        {
            ArrayStorageFixture f( bits );
            f.storage().write( 8, u8( 31 ) );
            const auto address = f.symbolic_pointer();
            f.storage().write( address, f.byte( 47 ) );
            SYMSALA_CHECK( !f.storage().is_pages() );

            const auto aliases = address == f.pointer( 8 );
            f.check_byte( f.storage().read( 8 ), ite( aliases, f.ctx.bv_val( 47, 8 ),
                f.ctx.bv_val( 31, 8 ) ), f.ctx.bool_val( true ) );

            const auto elsewhere = address == f.pointer( 9 );
            SYMSALA_CHECK_EXPR( f.solvers, f.storage().read( 9 ).initialized, elsewhere );

            auto sibling = f.memory.fork( f.state );
            const auto old = f.storage().read( 8 );
            mem::memory_data( sibling ).storage.write( 8, u8( 63 ) );
            f.storage().write( 9, mem::Byte{} );
            f.check_byte( f.storage().read( 8 ), old.value, old.initialized );
            f.check_byte( mem::memory_data( sibling ).storage.read( 8 ), 63 );
            SYMSALA_CHECK_EXPR( f.solvers,
                mem::memory_data( sibling ).storage.read( 9 ).initialized, elsewhere );
        } );

        subtest( prefix + "symbolic_initializedness_promotes_at_a_concrete_address", [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto initialized = f.ctx.fresh( "initialized", f.ctx.bool_sort() );
            f.storage().write( f.pointer( 7 ), { f.ctx.bv_val( 81, 8 ), initialized } );
            SYMSALA_CHECK( !f.storage().is_pages() );

            f.check_byte( f.storage().read( 7 ), f.ctx.bv_val( 81, 8 ), initialized );
            f.storage().copy( 8, 7, 1 );
            f.check_byte( f.storage().read( 8 ), f.ctx.bv_val( 81, 8 ), initialized );
        } );

        subtest( prefix + "copy_preserves_snapshot_values_and_initializedness", [ = ]
        {
            for ( const auto backwards : { false, true } )
            {
                ArrayStorageFixture f( bits );
                f.storage().write( 255, u8( 1 ) );
                f.storage().write( 256, u8( 2 ) );
                f.storage().write( 258, u8( 4 ) );
                f.promote();
                const u64 source = backwards ? 255 : 256;
                const u64 destination = backwards ? 256 : 255;
                const auto snapshot = f.storage();

                f.storage().copy( destination, source, 4 );
                for ( u64 i = 0; i < 4; ++i )
                {
                    const auto old = snapshot.read( source + i );
                    f.check_byte( f.storage().read( destination + i ), old.value, old.initialized );
                }

                f.storage().copy( destination, destination, 4 );
                f.storage().copy( f.memory.layout().max(), f.memory.layout().max(), 0 );
            }
        } );

        subtest( prefix + "invalid_inputs_do_not_promote_or_mutate_pages", [ = ]
        {
            ArrayStorageFixture f( bits );
            f.storage().write( 1, u8( 5 ) );
            SYMSALA_CHECK_THROWS_AS( f.storage().read( f.ctx.bv_val( 0, 16 ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.storage().write( f.symbolic_pointer(),
                { f.ctx.bv_val( 0, 16 ), f.ctx.bool_val( true ) } ), exc::Error );

            smt::Context other( smt::ProviderKind::Z3 );
            SYMSALA_CHECK_THROWS_AS( f.storage().write( 1,
                other.terms().bv_val( 0, 8 ) ), exc::Error );

            if ( bits == 32 )
            {
                SYMSALA_CHECK_THROWS_AS( f.storage().write(
                    u64( 1 ) << 32, u8( 0 ) ), exc::Error );
            }

            SYMSALA_CHECK_THROWS_AS( f.storage().copy(
                f.memory.layout().max(), 0, 2 ), exc::Error );
            SYMSALA_CHECK( f.storage().is_pages() );
            f.check_byte( f.storage().read( 1 ), 5 );
        } );
    }
}

SYMSALA_TEST( array_backed_memory_operations )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + "_";

        subtest( prefix + "concrete_operations_use_array_storage", [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto source = f.allocate( 8 );
            const auto uninitialized = f.allocate( 4, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            f.store( source, f.ctx.bv_val( 0x8877665544332211ull, 64 ) );
            f.promote();
            SYMSALA_CHECK_EXPR( f.solvers, f.load( source, 8 ),
                f.ctx.bv_val( 0x8877665544332211ull, 64 ) );

            f.fault( f.memory.load( f.memory.fork( f.state ), uninitialized,
                f.load_spec( 1 ) ), mem::FaultKind::Uninitialized );

            const auto destination = f.allocate( 8 );
            f.copy( destination, source, 8 );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( destination, 8 ), f.load( source, 8 ) );

            f.copy( destination, uninitialized, 4 );
            f.fault( f.memory.load( f.memory.fork( f.state ), destination, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );
            f.fill( destination, f.ctx.bv_val( 0xab, 8 ), 4 );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( destination, 4 ),
                f.ctx.bv_val( 0xabababab, 32 ) );

            f.symbolize( destination, 2 );
            const auto symbolic = f.load( destination, 2 );
            SYMSALA_CHECK( !symbolic.is_numeral() );

            f.copy( f.offset( destination, 2 ), destination, 2 );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( f.offset( destination, 2 ), 2 ), symbolic );

            const auto resized = f.reallocate( destination, 12 );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( resized, 2 ), symbolic );

            f.fault( f.memory.load( f.memory.fork( f.state ),
                f.offset( resized, 8 ), f.load_spec( 1 ) ),
                mem::FaultKind::Uninitialized );
            f.fault( f.memory.load( f.memory.fork( f.state ),
                destination, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );

            f.deallocate( resized );
            f.fault( f.memory.load( f.memory.fork( f.state ),
                resized, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "array_allocations_and_low_bit_accesses", [ = ]
        {
            ArrayStorageFixture f( bits );
            f.promote();
            const auto symbolic = f.allocate( 2, mem::StorageDuration::Heap,
                mem::InitialContents::Symbolic );
            const auto first = f.load( symbolic, 1 );
            const auto second = f.load( f.offset( symbolic, 1 ), 1 );
            auto solver = f.solvers.create();
            solver.add( first != second );
            SYMSALA_CHECK_EQUAL( solver.check(), smt::SolverStatus::SAT );

            auto store = f.store_spec( 1 );
            store.access.value_bits = 1;
            store.access.sub_byte = mem::SubBytePolicy::LowBit;
            f.accept( f.state, f.memory.store( f.memory.fork( f.state ), symbolic,
                f.ctx.bv_val( 1, 1 ), store ) );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( symbolic, 1 ), f.ctx.bv_val( 1, 8 ) );

            auto load = f.load_spec( 1 );
            load.access.value_bits = 1;
            load.access.sub_byte = mem::SubBytePolicy::LowBit;
            SYMSALA_CHECK_EXPR( f.solvers, f.accept( f.state, f.memory.load(
                f.memory.fork( f.state ), symbolic, load ) ), f.ctx.bv_val( 1, 1 ) );
        } );

        subtest( prefix + "array_conditional_stores_preserve_forked_states", [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto address = f.allocate( 1 );
            f.promote();
            auto sibling = f.memory.fork( f.state );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.store_spec( 1 );
            spec.enable = enable;
            auto step = f.memory.store( f.memory.fork( f.state ),
                address, f.ctx.bv_val( 9, 8 ), spec );

            SYMSALA_CHECK_EQUAL( step.size(), 2u );
            f.check_byte( mem::memory_data( step[ 0 ].state() )
                .storage.read( *address.numeral_u64() ), 9 );
            f.check_byte( mem::memory_data( step[ 1 ].state() )
                .storage.read( *address.numeral_u64() ), 0 );
            f.check_byte( mem::memory_data( sibling )
                .storage.read( *address.numeral_u64() ), 0 );
        } );

        subtest( prefix + "loads_guard_symbolic_initializedness", [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto address = f.allocate( 2 );
            const auto initialized = f.ctx.fresh( "initialized", f.ctx.bool_sort() );
            f.storage().write( address, { f.ctx.bv_val( 0x34, 8 ), initialized } );
            f.store( f.offset( address, 1 ), f.ctx.bv_val( 0x12, 8 ) );
            auto step = f.memory.load( f.memory.fork( f.state ), address, f.load_spec( 2 ) );
            f.check_conditional_load( step, !initialized,
                f.ctx.bv_val( 0x1234, 16 ) );

            auto spec = f.load_spec( 2 );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            spec.enable = enable;
            spec.fallback = f.ctx.bv_val( 0x9876, 16 );
            auto conditional = f.memory.load( f.memory.fork( f.state ), address, spec );
            f.check_conditional_load( conditional,
                enable && !initialized,
                ite( enable, f.ctx.bv_val( 0x1234, 16 ), *spec.fallback ) );

            spec.enable = f.ctx.bool_val( false );
            auto disabled = f.memory.load( f.memory.fork( f.state ), address, spec );
            SYMSALA_CHECK_EXPR( f.solvers,
                f.accept( f.state, std::move( disabled ) ), *spec.fallback );

            const auto second_initialized = f.ctx.fresh( "second_initialized", f.ctx.bool_sort() );
            f.storage().write( f.offset( address, 1 ),
                { f.ctx.bv_val( 0x12, 8 ), second_initialized } );
            const auto both = initialized && second_initialized;
            auto combined = f.memory.load( f.memory.fork( f.state ), address, f.load_spec( 2 ) );
            f.check_conditional_load( combined, !both,
                f.ctx.bv_val( 0x1234, 16 ) );

            f.storage().write( f.offset( address, 1 ), f.byte( 0, false ) );
            f.fault( f.memory.load( f.memory.fork( f.state ), address, f.load_spec( 2 ) ),
                mem::FaultKind::Uninitialized );
        } );

        subtest( prefix + "array_storage_does_not_bypass_allocator_checks", [ = ]
        {
            ArrayStorageFixture f( bits );
            const auto stack = f.allocate_stack( 1, 7 );
            f.promote();
            f.retire_scope( 7 );
            f.fault( f.memory.load( f.memory.fork( f.state ), stack, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.load( f.memory.fork( f.state ), f.pointer( 0 ), f.load_spec( 1 ) ),
                mem::FaultKind::InvalidAccess );
            const auto pointer = f.symbolic_pointer();
            const auto guarded = f.memory.load( f.memory.fork( f.state ),
                pointer, f.load_spec( 1 ) );

            auto retired = f.ctx.FALSE;
            auto invalid = f.ctx.FALSE;
            for ( u64 i = 0; i < guarded.size(); ++i )
            {
                SYMSALA_CHECK( guarded[ i ].is_fault() );
                if ( guarded[ i ].fault().kind == mem::FaultKind::UseAfterLifetime )
                    retired = retired || guarded[ i ].guard;
                else if ( guarded[ i ].fault().kind == mem::FaultKind::InvalidAccess )
                    invalid = invalid || guarded[ i ].guard;
                else
                    SYMSALA_CHECK_EXPR( f.solvers, guarded[ i ].guard, f.ctx.FALSE );
            }

            SYMSALA_CHECK_EXPR( f.solvers, retired, pointer == stack );
            SYMSALA_CHECK_EXPR( f.solvers, invalid, pointer != stack );

            mem::AllocRequest request{ .size = f.pointer( 2 ),
                .contents = mem::InitialContents::Zero,
                .permissions = { .read = false, .write = true } };
            const auto protected_address = f.accept( f.state,
                f.memory.allocate( f.memory.fork( f.state ), request ) ).base;
            f.fault( f.memory.load( f.memory.fork( f.state ), protected_address,
                f.load_spec( 1 ) ), mem::FaultKind::PermissionDenied );
            f.fault( f.memory.load( f.memory.fork( f.state ), protected_address,
                f.load_spec( 4 ) ), mem::FaultKind::OutOfBounds );
        } );
    }
}

} // namespace sala::sym::test
