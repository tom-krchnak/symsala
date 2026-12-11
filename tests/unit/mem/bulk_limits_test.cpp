#include "fixture/combinations.hpp"
#include "mem/fixture/bulk_limits.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( misaligned_copy_bytework_boundary )
{
    const std::array lengths = { BulkLimitsFixture::limit, BulkLimitsFixture::length };
    const std::array array_modes = { false, true };

    for_subtests( combinations( pointer_widths, lengths, array_modes ),
        [ & ]( const u32 bits, const u64 length, const bool array )
    {
        BulkLimitsFixture f( bits );
        const auto source = f.allocate_uninitialized( length );
        const auto buffer = f.allocate_uninitialized( length + 2 );
        const auto destination = f.offset( buffer, 1 );
        const auto symbolic = f.ctx.fresh( "copied_byte", f.ctx.bv_sort( 8 ) );

        f.store( source, f.ctx.bv_val( 17, 8 ) );
        f.store( f.offset( source, 1 ), symbolic );
        f.store( f.offset( source, length - 1 ), f.ctx.bv_val( 23, 8 ) );
        f.store( buffer, f.ctx.bv_val( 91, 8 ) );
        f.store( f.offset( destination, length ), f.ctx.bv_val( 92, 8 ) );
        f.store( f.offset( destination, length / 2 ), f.ctx.bv_val( 99, 8 ) );
        if ( array )
            f.storage().promote();

        const auto snapshot = f.memory.fork( f.state );
        f.copy( destination, source, length );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage().is_array(),
            .expected = array || length > BulkLimitsFixture::limit,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( destination, 1 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( f.offset( destination, 1 ), 1 ),
            .expected = symbolic,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( destination, length - 1 ), 1 ).numeral_u64(),
            .expected = 23u,
        } );
        f.check_uninitialized( f.offset( destination, length / 2 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( buffer, 1 ).numeral_u64(),
            .expected = 91u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( destination, length ), 1 ).numeral_u64(),
            .expected = 92u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load_snapshot( snapshot,
                f.offset( destination, length / 2 ) ).numeral_u64(),
            .expected = 99u,
        } );
    } );
}

SYMSALA_TEST( large_overlapping_moves_preserve_snapshot )
{
    const std::array source_offsets = { 0u, 1u };

    for_subtests( combinations( pointer_widths, source_offsets ),
        [ & ]( const u32 bits, const u32 source_offset )
    {
        BulkLimitsFixture f( bits );
        const auto buffer = f.allocate_uninitialized( f.length + 1 );
        const auto source = f.offset( buffer, source_offset );
        const auto destination = f.offset( buffer, 1 - source_offset );

        f.store( source, f.ctx.bv_val( 17, 8 ) );
        f.store( f.offset( source, f.length - 1 ), f.ctx.bv_val( 23, 8 ) );

        const auto snapshot = f.memory.fork( f.state );
        f.copy( destination, source, f.length, mem::OverlapPolicy::Allow );

        SYMSALA_CHECK( f.storage().is_array() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( destination, 1 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( destination, f.length - 1 ), 1 ).numeral_u64(),
            .expected = 23u,
        } );
        f.check_uninitialized( f.offset( destination, f.length / 2 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load_snapshot( snapshot, source ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load_snapshot( snapshot,
                f.offset( source, f.length - 1 ) ).numeral_u64(),
            .expected = 23u,
        } );
    } );
}

SYMSALA_TEST( huge_aligned_copies_remain_sparse )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        BulkLimitsFixture f( bits );
        const u64 length = u64( 1 ) << ( bits == 32 ? 28 : 40 );
        const u64 destination = length * 4;

        f.storage().write( 1, mem::Byte( u8( 17 ) ) );
        f.storage().write( length - 1, mem::Byte( u8( 23 ) ) );
        f.storage().write( destination + length / 2, mem::Byte( u8( 99 ) ) );

        f.storage().copy( destination, 0, length );

        SYMSALA_CHECK( f.storage().is_pages() );
        f.check_byte( {
            .actual = f.storage().read( destination + 1 ),
            .expected = f.byte( 17 ) } );
        f.check_byte( {
            .actual = f.storage().read( destination + length - 1 ),
            .expected = f.byte( 23 ) } );
        SYMSALA_CHECK( f.storage().read(
            destination + length / 2 ).initialized.is_false() );
    } );
}

SYMSALA_TEST( large_concrete_fills_use_compact_ranges )
{
    const std::array symbolic_values = { false, true };
    const std::array array_modes = { false, true };

    for_subtests( combinations( pointer_widths, symbolic_values, array_modes ),
        [ & ]( const u32 bits, const bool symbolic, const bool array )
    {
        BulkLimitsFixture f( bits );
        const auto buffer = f.allocate_uninitialized( f.length + 2 );
        const auto destination = f.offset( buffer, 1 );
        const auto value = symbolic
            ? f.ctx.fresh( "filled_byte", f.ctx.bv_sort( 8 ) )
            : f.ctx.bv_val( 73, 8 );
        f.store( buffer, f.ctx.bv_val( 91, 8 ) );
        f.store( f.offset( destination, f.length ), f.ctx.bv_val( 92, 8 ) );
        if ( array )
            f.storage().promote();

        const auto snapshot = f.memory.fork( f.state );
        f.fill( destination, value, f.length );

        SYMSALA_CHECK( f.storage().is_array() );

        const std::array offsets = { u64( 0 ), f.length / 2, f.length - 1 };
        for_subtests( combinations( offsets ), [ & ]( const u64 offset )
        {
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = f.load( f.offset( destination, offset ), 1 ),
                .expected = value,
            } );
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( buffer, 1 ).numeral_u64(),
            .expected = 91u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( destination, f.length ), 1 ).numeral_u64(),
            .expected = 92u,
        } );
        SYMSALA_CHECK( f.storage( snapshot ).read(
            *destination.simplify().numeral_u64() ).initialized.is_false() );
    } );
}

SYMSALA_TEST( large_concrete_symbolization_is_fresh_and_bounded )
{
    const std::array array_modes = { false, true };

    for_subtests( combinations( pointer_widths, array_modes ),
        [ & ]( const u32 bits, const bool array )
    {
        BulkLimitsFixture f( bits );
        const auto buffer = f.allocate_uninitialized( f.length + 2 );
        const auto destination = f.offset( buffer, 1 );
        f.store( buffer, f.ctx.bv_val( 91, 8 ) );
        f.store( f.offset( destination, f.length ), f.ctx.bv_val( 92, 8 ) );
        if ( array )
            f.storage().promote();

        const auto snapshot = f.memory.fork( f.state );
        f.symbolize( destination, f.length );

        SYMSALA_CHECK( f.storage().is_array() );
        const auto first = f.load( destination, 1 );
        const auto last = f.load( f.offset( destination, f.length - 1 ), 1 );
        f.check_can_differ( first, last );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( destination, 1 ),
            .expected = first,
        } );

        f.symbolize( destination, f.length );
        f.check_can_differ( first, f.load( destination, 1 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( buffer, 1 ).numeral_u64(),
            .expected = 91u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( destination, f.length ), 1 ).numeral_u64(),
            .expected = 92u,
        } );
        SYMSALA_CHECK( f.storage( snapshot ).read(
            *destination.simplify().numeral_u64() ).initialized.is_false() );
    } );
}

SYMSALA_TEST( large_initialized_allocations_use_compact_ranges )
{
    const std::array contents = { mem::InitialContents::Zero,
        mem::InitialContents::Symbolic };
    const std::array array_modes = { false, true };

    for_subtests( combinations( pointer_widths, contents, array_modes ),
        [ & ]( const u32 bits, const mem::InitialContents initial, const bool array )
    {
        BulkLimitsFixture f( bits );
        const auto neighbor = f.allocate( 1 );
        f.store( neighbor, f.ctx.bv_val( 91, 8 ) );
        if ( array )
            f.storage().promote();

        const auto snapshot = f.memory.fork( f.state );

        const auto address = f.allocate( f.length,
            mem::StorageDuration::Heap, initial );

        SYMSALA_CHECK( f.storage().is_array() );
        SYMSALA_CHECK( f.allocator().is_concrete() );
        const auto first = f.load( address, 1 );
        const auto last = f.load( f.offset( address, f.length - 1 ), 1 );
        if ( initial == mem::InitialContents::Zero )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = first.numeral_u64(),
                .expected = 0u
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = last.numeral_u64(),
                .expected = 0u
            } );
        }
        else
        {
            f.check_can_differ( first, last );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = f.load( address, 1 ),
                .expected = first,
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( neighbor, 1 ).numeral_u64(),
            .expected = 91u,
        } );
        SYMSALA_CHECK( !f.allocator( snapshot ).find( *address.numeral_u64() ) );
    } );
}

SYMSALA_TEST( large_reallocation_preserves_bytes_and_lifetimes )
{
    const std::array growth_modes = { false, true };

    for_subtests( combinations( pointer_widths, growth_modes ),
        [ & ]( const u32 bits, const bool grow )
    {
        BulkLimitsFixture f( bits );
        const u64 old_size = f.length + 4;
        const u64 new_size = grow ? old_size + 2 : old_size - 2;
        const u64 copied = std::min( old_size, new_size );
        const auto old = f.allocate_uninitialized( old_size );
        f.store( old, f.ctx.bv_val( 17, 8 ) );
        f.store( f.offset( old, copied - 1 ), f.ctx.bv_val( 23, 8 ) );
        const auto snapshot = f.memory.fork( f.state );

        const auto fresh = f.reallocate( old, new_size );

        SYMSALA_CHECK( f.storage().is_array() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( fresh, 1 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( fresh, copied - 1 ), 1 ).numeral_u64(),
            .expected = 23u,
        } );
        f.check_uninitialized( f.offset( fresh, copied / 2 ) );
        if ( grow )
            f.check_uninitialized( f.offset( fresh, copied ) );

        const auto retired = f.memory.load(
            f.memory.fork( f.state ), old, f.load_spec( 1 ) );
        f.check_fault( {
            .step = retired,
            .expected = mem::FaultKind::UseAfterLifetime
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load_snapshot( snapshot, old ).numeral_u64(),
            .expected = 17u,
        } );
    } );
}

} // namespace sala::sym::test
