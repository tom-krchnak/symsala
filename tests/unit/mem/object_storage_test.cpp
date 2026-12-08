#include "fixture/object_storage.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( tighter_bounds_certify_the_whole_object_access_on_this_path )
{
    for_pointer_widths( []( u32 bits )
    {
        ObjectStorageFixture f( bits );
        const auto base = f.allocate( 160 );
        const auto idx = f.address();
        const auto ptr = base + idx * f.pointer( 8 );
        const auto ten = f.pointer( 10 );
        const auto lower = sge( idx, f.pointer( 0 ) ).simplify();
        const auto upper = slt( idx, ten ).simplify();
        const auto probe = [ & ]( const Expr &p, u64 bytes )
        {
            return mem::ObjectRange::find( f.allocator(), p,
                bytes, mem::AccessKind::Write, f.path );
        };

        f.path = { upper };
        SYMSALA_CHECK( !probe( ptr, 4 ) );
        f.path = { lower, upper };
        for ( u32 j = 0; j < 11; ++j )
            f.path.push_back( f.ctx.fresh( "unrelated_fact", f.ctx.bool_sort() ) );

        const auto object = probe( ptr, 4 );
        SYMSALA_CHECK( object && object->base() == *base.numeral_u64() );
        SYMSALA_CHECK( object->size() == 160 );

        for ( u64 i = 0; i < 10; ++i )
            f.check_possible( idx == f.pointer( i ) );

        f.check_equivalent( {
            .actual = object->offset( 3 ),
            .expected = idx * f.pointer( 8 ) + f.pointer( 3 ),
        } );
        SYMSALA_CHECK( !probe( ptr, 89 ) );
        SYMSALA_CHECK( !probe( base + idx * f.pointer( 32 ), 4 ) );
        SYMSALA_CHECK( !probe( base + idx * f.pointer( f.memory.layout().max() ), 4 ) );
        SYMSALA_CHECK( !probe( ptr + f.symbolic_pointer( "independent" ), 4 ) );

        f.path = { lower, upper || f.ctx.fresh( "other_arm", f.ctx.bool_sort() ) };
        SYMSALA_CHECK( !probe( ptr, 4 ) );
        f.path = { uge( ten, idx ) };
        SYMSALA_CHECK( probe( ptr, 4 ) );
        auto fresh = f.memory.fork( f.state );
        f.deallocate( base );
        SYMSALA_CHECK( !probe( ptr, 4 ) );
        f.state = std::move( fresh );
        f.path.clear();
        SYMSALA_CHECK( !probe( ptr, 4 ) );
    } );
}

SYMSALA_TEST( localized_word_store_preserves_aliases_disabled_arm_and_siblings )
{
    for_pointer_widths( []( u32 bits )
    {
        ObjectStorageFixture f( bits );
        const auto base = f.allocate( 66, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto outside = f.allocate( 66 );
        const auto start = *base.numeral_u64();

        f.storage().write( start + 5, u8( 17 ) );
        const auto index = f.address() & f.pointer( 63 );
        const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 16 ) );
        const auto enabled = f.ctx.fresh( "enabled", f.ctx.bool_sort() );

        auto spec = f.store_spec( 2 );
        spec.enable = enabled;
        auto flat = f.flat_copy( f.state );
        auto a = f.memory.store( f.memory.fork( f.state ), base + index, word, spec );
        auto b = f.memory.store( f.memory.fork( flat ), base + index, word, spec );

        f.same_guards( a, b );

        for ( u64 j = 0; j < 2; ++j )
        {
            const auto &left = f.granted( a, j );
            const auto &right = f.granted( b, j );

            f.check_equivalent( {
                .actual = left.guard,
                .expected = j == 0 ? enabled : !enabled,
            } );
            f.check_equivalent( {
                .actual = left.guard,
                .expected = right.guard,
            } );
            f.same_bytes( left.state(), right.state() );
        }

        auto local = f.memory.fork( f.granted( a ).state() );
        flat = f.memory.fork( f.granted( b ).state() );

        SYMSALA_CHECK( f.storage( local ).kind() == mem::ByteStorageKind::Objects );
        SYMSALA_CHECK( f.storage( f.granted( a, 1 ).state() ).is_pages() );
        SYMSALA_CHECK( f.storage().is_pages() );
        SYMSALA_CHECK( !f.storage( local ).read_native( start + 65, 2 ) );
        SYMSALA_CHECK( f.storage( local ).read_native( *outside.numeral_u64(), 2 ) == 0 );

        const auto saved = f.memory.fork( local );
        auto condition = f.ctx.fresh( "initialized", f.ctx.bool_sort() );
        const mem::StorageByte patch{ f.ctx.bv_val( 72, 8 ), condition };
        f.storage( local ).write( f.offset( base, 5 ), patch );
        f.storage( flat ).write( f.offset( base, 5 ), patch );
        f.compare_load( local, flat, f.offset( base, 5 ), f.load_spec( 1 ) );

        const auto window = base + ( f.symbolic_pointer( "narrow" ) & f.pointer( 7 ) );
        f.compare_load( local, flat, window, f.load_spec( 2 ) );
        f.same_bytes( saved, f.granted( b ).state() );
        f.check_byte( {
            .actual = f.storage().read( start + 5 ),
            .expected = f.byte( 17 ),
        } );
    } );
}

SYMSALA_TEST( ambiguous_write_and_cross_object_copy_merge_current_roots )
{
    for_pointer_widths( []( u32 bits )
    {
        ObjectStorageFixture f( bits );
        const auto a = f.allocate( 66 ), b = f.allocate( 66 );
        const auto denied = f.allocate_with_permissions( 66,
            { .read = false, .write = false } );
        const auto i = f.address() & f.pointer( 63 );
        auto flat = f.flat_copy( f.state );

        for ( const auto &base : { a, b } )
        {
            const auto ptr = base + i;
            const auto val = f.ctx.bv_val( base.identical( a ) ? 17 : 23, 8 );
            auto left = f.memory.store( f.memory.fork( f.state ), ptr, val, f.store_spec( 1 ) );
            auto right = f.memory.store( f.memory.fork( flat ), ptr, val, f.store_spec( 1 ) );

            f.same_guards( left, right );
            f.state = std::move( f.granted( left ).state() );
            flat = std::move( f.granted( right ).state() );
        }

        const auto side = f.ctx.fresh( "object", f.ctx.bool_sort() );
        const auto choice = ite( side, a + i, b + i );
        const auto value = f.ctx.bv_val( 219, 8 );

        auto left = f.memory.store( f.memory.fork( f.state ), choice, value, f.store_spec( 1 ) );
        auto right = f.memory.store( f.memory.fork( flat ), choice, value, f.store_spec( 1 ) );
        f.same_guards( left, right );

        auto &after = f.granted( left ).state();
        SYMSALA_CHECK( f.storage( after ).is_array() );
        f.same_bytes( after, f.granted( right ).state() );

        for ( bool yes : { true, false } )
        {
            const auto target = ( yes ? a : b ) + i;
            const auto guard = yes ? side : !side;
            f.check_possible( guard );
            f.check_equivalent( {
                .actual = guard && f.storage( after ).read( target ).value != value,
                .expected = f.ctx.FALSE,
            } );
            auto before = f.memory.fork( f.state );
            f.check_possible( guard && f.storage( before ).read( target ).value != value );
        }

        auto spec = f.load_spec( 2 );
        spec.enable = f.ctx.fresh( "read_enabled", f.ctx.bool_sort() );
        spec.fallback = f.ctx.bv_val( 531, 16 );

        for ( const auto &bad : { denied, f.offset( b, 65 ),
                f.pointer( f.memory.layout().max() ) } )
            f.compare_load( f.state, flat, ite( side, a + i, bad ), spec );

        spec.access.alignment = 2;
        f.compare_load( f.state, flat, a + i, spec );

        const auto saved = f.memory.fork( f.state );
        for ( const auto &src : { a, b } )
        {
            const auto dst = src.identical( a ) ? b : f.offset( b, 1 );
            auto x = f.memory.copy( f.memory.fork( f.state ), dst, src,
                f.pointer( 7 ), mem::OverlapPolicy::Allow );
            auto y = f.memory.copy( f.memory.fork( flat ), dst, src,
                f.pointer( 7 ), mem::OverlapPolicy::Allow );
            f.same_guards( x, y );

            f.state = std::move( f.granted( x ).state() );
            flat = std::move( f.granted( y ).state() );
            f.same_bytes( f.state, flat );
        }

        auto retire = f.memory.deallocate( f.memory.fork( saved ), ite( side, a, b ) );
        auto &dead = f.granted( retire ).state();
        SYMSALA_CHECK( f.allocator( dead ).is_symbolic() );
        f.compare_load( dead, f.flat_copy( dead ), a + i, f.load_spec( 1 ) );

        const auto read = f.memory.load( f.memory.fork( dead ), a + i, f.load_spec( 1 ) );
        f.check_equivalent( {
            .actual = f.fault_guard( read, mem::FaultKind::UseAfterLifetime ),
            .expected = side,
        } );
    } );
}

SYMSALA_TEST( certificate_at_last_address_preserves_empty_cells_on_import )
{
    for_pointer_widths( []( u32 bits )
    {
        ObjectStorageFixture f( bits );
        const auto maximum = f.memory.layout().max();

        const auto empty = mem::InitialContents::Uninitialized;
        const auto heap = mem::StorageDuration::Heap;
        const auto large = f.allocate( maximum - 66, heap, empty );
        const auto end = f.allocate( 66, heap, empty );

        f.storage().write( maximum, u8( 19 ) );
        f.storage().write( maximum - 66, u8( 27 ) );
        auto flat = f.flat_copy( f.state );
        const auto index = f.address() & f.pointer( 63 );
        const auto byte = f.ctx.bv_val( 71, 8 );

        for ( auto ptr : { large + index, f.offset( end, 2 ) + index } )
        {
            auto left = f.memory.store( f.memory.fork( f.state ), ptr, byte, f.store_spec( 1 ) );
            auto right = f.memory.store( f.memory.fork( flat ), ptr, byte, f.store_spec( 1 ) );
            f.same_guards( left, right );

            f.state = std::move( f.granted( left ).state() );
            flat = std::move( f.granted( right ).state() );
            SYMSALA_CHECK( f.storage().kind() == mem::ByteStorageKind::Objects );
        }

        f.same_bytes( f.state, flat );
        f.compare_load( f.state, flat, f.pointer( maximum ), f.load_spec( 1 ) );

        const auto range = mem::ObjectRange::find( f.allocator(),
            f.offset( end, 2 ) + index, 2, mem::AccessKind::Write, {} );
        SYMSALA_CHECK( !range );
    } );
}

SYMSALA_TEST( signed_index_needs_nonnegativity_and_only_top_level_conjuncts )
{
    for_pointer_widths( []( u32 bits )
    {
        ObjectStorageFixture f( bits );
        const auto base = f.allocate( 91 );
        const auto idx = f.address(), limit = f.pointer( 11 );
        const auto pointer = base + idx * f.pointer( 8 );
        const auto permitted = [ & ]()
        {
            return mem::ObjectRange::find( f.allocator(),
                pointer, 4, mem::AccessKind::Read, f.path );
        };

        const std::array bounds1 = { ult( idx, limit ), ugt( limit, idx ),
            !uge( idx, limit ), !ule( limit, idx ) };
        for ( const auto &bound : bounds1 )
        {
            f.path = { bound };
            SYMSALA_CHECK( permitted() );
            f.check_possible( idx == f.pointer( 10 ) );
        }

        const std::array bounds2 = { ule( idx, limit ), uge( limit, idx ),
            !ugt( idx, limit ), !ult( limit, idx ) };
        for ( const auto &bound : bounds2 )
        {
            f.path = { bound };
            f.check_possible( idx == limit );
            SYMSALA_CHECK( !permitted() );
        }

        const std::array bounds3 = { slt( idx, limit ), sgt( limit, idx ),
            !sge( idx, limit ), !sle( limit, idx ) };
        for ( const auto &bound : bounds3 )
        {
            const auto lower = sgt( idx, f.pointer( f.memory.layout().max() ) );
            f.path = { bound };
            f.check_possible( idx == f.pointer( f.memory.layout().max() ) );
            SYMSALA_CHECK( !permitted() );
            f.path = { lower && bound };
            SYMSALA_CHECK( permitted() );
            f.path = { lower || bound };
            SYMSALA_CHECK( !permitted() );
            f.path = { lower, !bound };
            SYMSALA_CHECK( !permitted() );
        }
    } );
}

} // namespace sala::sym::test
