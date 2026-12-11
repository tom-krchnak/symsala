#include "fixture/snapshot.hpp"
#include "fixture/combinations.hpp"

#include <algorithm>
#include <limits>
#include <random>


namespace sala::sym::test
{

SYMSALA_TEST( state_snapshots_share_read_only_roots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SnapshotFixture f( bits );

        const auto address = f.allocate( 8 );
        const auto original = SnapshotFixture::root( f.state );

        auto child = f.memory.fork( f.state );
        mem::State assigned;
        assigned = child;
        assigned = assigned;

        SYMSALA_CHECK( SnapshotFixture::root( child ) == original );
        SYMSALA_CHECK( SnapshotFixture::root( assigned ) == original );

        for ( u32 i = 0; i < 20; ++i )
        {
            const auto loaded = f.accept( child,
                f.memory.load( std::move( child ), address, f.load_spec( 8 ) ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = loaded.numeral_u64(),
                .expected = 0u
            } );
            SYMSALA_CHECK( SnapshotFixture::root( child ) == original );
        }

        f.accept( child, f.memory.store( std::move( child ), address,
            f.ctx.bv_val( 73, 64 ), f.store_spec( 8 ) ) );
        SYMSALA_CHECK( SnapshotFixture::root( child ) != original );
        SYMSALA_CHECK( SnapshotFixture::root( assigned ) == original );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 8 ).numeral_u64(),
            .expected = 0u
        } );
        SYMSALA_CHECK( SnapshotFixture::root( f.state ) == original );

        mem::State moved( std::move( child ) );
        SYMSALA_CHECK( !child.has_storage() );

        assigned = std::move( moved );
        SYMSALA_CHECK( !moved.has_storage() );

        const auto loaded = f.accept( assigned,
            f.memory.load( std::move( assigned ), address, f.load_spec( 8 ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = loaded.numeral_u64(),
            .expected = 73u
        } );
    } );
}

SYMSALA_TEST( array_reads_share_roots_but_promotion_is_isolated )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SnapshotFixture f( bits );

        const auto address = f.allocate( 8 );
        const auto original = SnapshotFixture::root( f.state );
        auto child = f.memory.fork( f.state );
        const auto index = f.symbolic_pointer();
        auto reads = f.memory.load( std::move( child ), index, f.load_spec( 1 ) );
        bool success = false;

        for ( u64 i = 0; i < reads.size(); ++i )
        {
            const auto &arm = reads[ i ];
            if ( !arm.is_success() )
                continue;

            success = true;
            SYMSALA_CHECK( SnapshotFixture::root( arm.state() ) != original );
            SYMSALA_CHECK( f.storage( arm.state() ).is_array() );
        }

        SYMSALA_CHECK( success );
        SYMSALA_CHECK( SnapshotFixture::root( f.state ) == original );
        SYMSALA_CHECK( std::as_const( f ).storage().is_pages() );

        f.symbolize( address, 8 );
        const auto array_root = SnapshotFixture::root( f.state );
        child = f.memory.fork( f.state );
        auto first = f.accept( child,
            f.memory.load( std::move( child ), address, f.load_spec( 8 ) ) );
        auto second = f.accept( child,
            f.memory.load( std::move( child ), address, f.load_spec( 8 ) ) );

        SYMSALA_CHECK( first.identical( second ) );
        SYMSALA_CHECK( SnapshotFixture::root( child ) == array_root );
        SYMSALA_CHECK( SnapshotFixture::root( f.state ) == array_root );
    } );
}

SYMSALA_TEST( conditional_writes_keep_the_disabled_snapshot )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SnapshotFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto original = SnapshotFixture::root( f.state );
        const auto enabled = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        auto spec = f.store_spec( 4 );
        spec.enable = enabled;
        auto arms = f.memory.store( f.memory.fork( f.state ), address,
            f.ctx.bv_val( 29, 32 ), spec );

        SYMSALA_CHECK( arms.size() == 2 );

        for ( u64 i = 0; i < arms.size(); ++i )
        {
            auto &arm = arms[ i ];
            SYMSALA_CHECK( arm.is_success() );

            const auto root = SnapshotFixture::root( arm.state() );
            auto read = f.memory.load( f.memory.fork( arm.state() ), address, f.load_spec( 4 ) );
            const auto loaded = f.success( read ).value();

            f.check_under( arm.guard, loaded,
                ite( enabled, f.ctx.bv_val( 29, 32 ), f.ctx.bv_zero( 32 ) ) );
            f.check_under( arm.guard, enabled, f.ctx.bool_val( root != original ) );
        }

        SYMSALA_CHECK( SnapshotFixture::root( f.state ) == original );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u
        } );
    } );
}

SYMSALA_TEST( allocation_and_lifetime_metadata_detach )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SnapshotFixture f( bits );

        const auto address = f.allocate_stack( 8, 17 );
        const auto original = SnapshotFixture::root( f.state );
        auto retired = f.memory.retire_scope( f.memory.fork( f.state ), 17 );
        SYMSALA_CHECK( SnapshotFixture::root( retired ) != original );

        auto read = f.memory.load( std::move( retired ), address, f.load_spec( 1 ) );
        f.check_fault( {
            .step = read,
            .expected = mem::FaultKind::UseAfterLifetime
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 1 ).numeral_u64(),
            .expected = 0u
        } );

        const auto heap = f.allocate( 8 );
        auto freed = f.memory.deallocate( f.memory.fork( f.state ), heap );
        auto failure = f.memory.load( std::move( f.success( freed ).state() ),
            heap, f.load_spec( 1 ) );

        f.check_fault( {
            .step = failure,
            .expected = mem::FaultKind::UseAfterLifetime
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( heap, 1 ).numeral_u64(),
            .expected = 0u
        } );
    } );
}

SYMSALA_TEST( stores_and_allocator_mutations_preserve_sibling_histories )
{
    const std::array symbolic_modes = { false, true };
    const std::array array_modes = { false, true };

    for_subtests( combinations( pointer_widths, symbolic_modes, array_modes ),
        [ & ]( const u32 bits, const bool symbolic, const bool array )
    {
        SnapshotFixture f( bits );
        std::vector< Expr > addresses;
        addresses.reserve( 129 );
        for ( u32 i = 0; i < 129; ++i )
        {
            addresses.push_back( f.allocate( 1, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized ) );
        }
        if ( symbolic )
            f.allocator().promote( f.ctx, f.memory.layout() );
        if ( array )
            f.storage().promote();
        f.store( addresses.front(), f.ctx.bv_val( 17, 8 ) );
        const auto original = SnapshotFixture::root( f.state );
        auto child = f.memory.fork( f.state );

        f.accept( child, f.memory.store( std::move( child ), addresses.front(),
            f.ctx.bv_val( 73, 8 ), f.store_spec( 1 ) ) );

        SYMSALA_CHECK( SnapshotFixture::root( child ) != original );
        SYMSALA_CHECK( SnapshotFixture::root( f.state ) == original );
        const auto first = *addresses.front().numeral_u64();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( std::as_const( child ) )
                .read( first ).value.numeral_u64(),
            .expected = 73u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = std::as_const( f ).storage()
                .read( first ).value.numeral_u64(),
            .expected = 17u
        } );

        const auto allocation = f.accept( child, f.memory.allocate( std::move( child ),
            mem::AllocRequest{ .size = f.pointer( 1 ) } ) );
        f.accept( child, f.memory.deallocate( std::move( child ), addresses.back() ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( std::as_const( child ) ).size(),
            .expected = 130u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = std::as_const( f ).allocator().size(),
            .expected = 129u
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.live_base( child, f.memory.layout(), addresses.back() ),
            .expected = f.ctx.FALSE
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.live_base( f.state, f.memory.layout(), addresses.back() ),
            .expected = f.ctx.TRUE
        } );

        const auto sibling_allocation = f.allocate( 1, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = sibling_allocation,
            .expected = allocation.base
        } );
    } );
}

SYMSALA_TEST( rejected_batches_keep_the_original_snapshot )
{
    const std::array symbolic_modes = { false, true };

    for_subtests( combinations( pointer_widths, symbolic_modes ),
        [ & ]( const u32 bits, const bool symbolic )
    {
        SnapshotFixture f( bits );
        if ( symbolic )
            f.allocator().promote( f.ctx, f.memory.layout() );
        const auto original = SnapshotFixture::root( f.state );
        auto child = f.memory.fork( f.state );
        const std::array sizes = { u64( 4 ), f.memory.layout().max() };
        std::vector< Expr > addresses{ f.pointer( 99 ) };

        SYMSALA_CHECK( !f.memory.allocate_stack_batch( child, 1, sizes, addresses ) );

        SYMSALA_CHECK( SnapshotFixture::root( child ) == original );
        SYMSALA_CHECK( SnapshotFixture::root( f.state ) == original );
        SYMSALA_CHECK_EQUAL( {
            .actual = addresses.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = addresses.front().numeral_u64(),
            .expected = 99u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( std::as_const( child ) ).size(),
            .expected = 0u
        } );
    } );
}

SYMSALA_TEST( page_prefixes_and_extreme_addresses )
{
    SnapshotFixture f( 64 );
    const std::array< u64, 8 > keys{ 0, 1, 2, 3, 8, u64( 1 ) << 20,
        u64( 1 ) << 55, std::numeric_limits< u64 >::max() / 256 };

    for ( const bool reverse : { false, true } )
    {
        mem::SparsePageStorage pages;
        for ( u32 j = 0; j < keys.size(); ++j )
        {
            const auto i = reverse ? keys.size() - j - 1 : j;
            pages.write( keys[ i ] * 256 + 255, u8( i + 1 ) );
        }

        auto snapshot = pages;
        for ( u32 i = 0; i < keys.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = pages.read( keys[ i ] * 256 + 255 ).concrete(),
                .expected = i + 1
            } );

            pages.write( keys[ i ] * 256 + 255, u8( 99 ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = snapshot.read( keys[ i ] * 256 + 255 ).concrete(),
                .expected = i + 1
            } );
        }

        SYMSALA_CHECK( pages.read( 4 * 256 ).is_empty() );
        u32 seen = 0;

        snapshot.for_each_populated( [ & ]( u64 at, const mem::Byte &byte )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = at,
                .expected = keys[ seen ] * 256 + 255
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.concrete(),
                .expected = ++seen
            } );
        } );

        SYMSALA_CHECK( seen == keys.size() );
    }
}

SYMSALA_TEST( sparse_range_erasure_collapses_and_reinserts )
{
    constexpr u64 length = u64( 1 ) << 40;
    mem::SparsePageStorage pages;
    for ( const auto at : { u64( 0 ), length / 2, length - 1, length + 7 } )
        pages.write( at, u8( 42 ) );
    const auto snapshot = pages;
    pages.copy( 0, 2 * length, length );

    SYMSALA_CHECK( pages.read( 0 ).is_empty() );
    SYMSALA_CHECK( pages.read( length / 2 ).is_empty() );
    SYMSALA_CHECK( pages.read( length - 1 ).is_empty() );
    SYMSALA_CHECK( pages.read( length + 7 ).is_concrete() );
    SYMSALA_CHECK( snapshot.read( length - 1 ).is_concrete() );

    for ( const auto at : { length / 2, u64( 0 ), length - 1 } )
        pages.write( at, u8( 19 ) );

    pages.copy( 256, 0, length );

    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( 256 ).concrete(),
        .expected = 19u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( length + 255 ).concrete(),
        .expected = 19u
    } );
    SYMSALA_CHECK( pages.read( length + 7 ).is_empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = snapshot.read( length + 7 ).concrete(),
        .expected = 42u
    } );
}

SYMSALA_TEST( maximum_prefix_depth_and_half_address_space_copy )
{
    mem::SparsePageStorage pages;
    for ( u32 bit = 0; bit < 56; ++bit )
        pages.write( ( u64( 1 ) << bit ) * 256, u8( bit + 1 ) );

    const auto snapshot = pages;
    for ( u32 bit = 0; bit < 56; ++bit )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = pages.read( ( u64( 1 ) << bit ) * 256 ).concrete(),
            .expected = bit + 1
        } );
    }

    const auto half = u64( 1 ) << 63;
    pages.copy( 0, half, half );

    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( 0 ).concrete(),
        .expected = 56u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( half ).concrete(),
        .expected = 56u
    } );
    SYMSALA_CHECK( pages.read( 256 ).is_empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = snapshot.read( 256 ).concrete(),
        .expected = 1u
    } );
}

SYMSALA_TEST( randomized_pages_match_a_byte_snapshot_oracle )
{
    SnapshotFixture f( 64 );
    mem::SparsePageStorage pages;
    std::vector< mem::Byte > oracle( 4096 );
    std::minstd_rand random( 8137 );
    const auto symbolic = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );

    for ( u32 step = 0; step < 250; ++step )
    {
        auto previous = pages;
        const auto before = oracle;
        if ( step % 3 )
        {
            const auto at = random() % oracle.size();
            auto byte = step % 5 == 0
                ? mem::Byte( symbolic )
                : mem::Byte( u8( random() ) );

            if ( step % 7 == 0 )
                byte = mem::Byte{};

            pages.write( at, byte );
            oracle[ at ] = std::move( byte );
        }
        else
        {
            const auto length = random() % 1025;
            auto source = random() % ( oracle.size() - length );
            auto dest = random() % ( oracle.size() - length );
            if ( step % 2 )
            {
                source = source / 256 * 256;
                dest = dest / 256 * 256;
            }

            pages.copy( dest, source, length );
            std::copy_n( before.begin() + source, length, oracle.begin() + dest );
        }

        f.check_pages( pages, oracle );
        f.check_pages( previous, before );
    }
}

} // namespace sala::sym::test
