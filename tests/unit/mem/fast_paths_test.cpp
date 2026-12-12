#include "fixture/fast_paths.hpp"
#include "fixture/symbolic_pointer.hpp"
#include "fixture/combinations.hpp"
#include "mem/ops/utils.hpp"

#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( concrete_literal_sizes )
{
    BackendFaultFixture f;

    for ( const u32 bits : { 32u, 64u, 128u } )
    {
        for ( const u64 size : { 0u, 1u, 4u } )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = mem::ops::concrete( f.ctx.bv_val( size, bits ) ),
                .expected = opt< u64 >{ size }
            } );
        }
    }

    const auto wide = concat( f.ctx.bv_val( 1, 64 ), f.ctx.bv_val( 0, 64 ) ).simplify();
    const auto before = f.faults.simplifications;
    SYMSALA_CHECK( !mem::ops::concrete( wide ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = before,
        .expected = 1u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.simplifications,
        .expected = before
    } );

    const auto x = f.ctx.fresh( "size", f.ctx.bv_sort( 64 ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = mem::ops::concrete( x - x ),
        .expected = opt< u64 >{ 0 }
    } );
    SYMSALA_CHECK( !mem::ops::concrete( x ) );
    SYMSALA_CHECK( !mem::ops::concrete( f.ctx.TRUE ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.simplifications,
        .expected = before + 2
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error, mem::ops::concrete( Expr{} ) );
}

SYMSALA_TEST( symbolic_word_round_trips )
{
    const std::array widths = { 8u, 32u, 64u, 128u };
    const std::array arrays = { false, true };
    for_subtests( combinations( pointer_widths, widths, arrays ),
        [ & ]( u32 bits, u32 width, bool array )
    {
        FastPathsFixture f( bits );

        const auto allocation = f.allocate( 300 );
        const auto address = f.offset( allocation, 254 );
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( width ) );
        const auto y = f.ctx.fresh( "y", f.ctx.bv_sort( width ) );
        const auto word = ( x * f.ctx.bv_val( 2, width ) - y ).simplify();
        if ( array )
            f.storage().promote();

        f.store( address, word );
        const auto loaded = f.load( address, width / 8 );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = loaded,
            .expected = word
        } );

        SYMSALA_CHECK( loaded.identical( word ) );

        f.store( address, x - x );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, width / 8 ).numeral_u64(),
            .expected = 0u
        } );

        if ( !array && width <= 64 )
        {
            const auto address_u64 = *address.simplify().numeral_u64();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage().read_native( address_u64, width / 8 ),
                .expected = opt< u64 >{ 0 }
            } );
        }
    } );
}

SYMSALA_TEST( word_partial_overwrites_and_copy )
{
    const std::array arrays = { false, true };
    for_subtests( combinations( pointer_widths, arrays ), [ & ]( u32 bits, bool array )
    {
        FastPathsFixture f( bits );

        const auto allocation = f.allocate( 300 );
        const auto address = f.offset( allocation, 254 );
        const auto destination = f.offset( allocation, 32 );
        const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 64 ) );
        const auto patch = f.ctx.fresh( "patch", f.ctx.bv_sort( 16 ) );
        if ( array )
            f.storage().promote();
        f.store( address, word );
        auto before = f.memory.fork( f.state );
        f.store( f.offset( address, 1 ), patch );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 8 ),
            .expected = concat( word.extract( 63, 24 ), concat( patch, word.extract( 7, 0 ) ) )
        } );
        auto old = f.memory.load( std::move( before ), address, f.load_spec( 8 ) );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.success( old ).value(),
            .expected = word
        } );

        f.store( f.offset( address, 1 ), word.extract( 23, 8 ) );
        const auto restored = f.load( address, 8 );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = restored,
            .expected = word
        } );
        SYMSALA_CHECK( restored.identical( word ) );
        f.copy( destination, address, 8 );
        const auto copied = f.load( destination, 8 );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = copied,
            .expected = word
        } );
        SYMSALA_CHECK( copied.identical( word ) );

        f.copy( f.offset( address, 1 ), address, 7, mem::OverlapPolicy::Allow );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 8 ),
            .expected = concat( word.extract( 55, 0 ), word.extract( 7, 0 ) )
        } );
    } );
}

SYMSALA_TEST( array_scalar_retains_authoritative_origin )
{
    const std::array widths = { 32u, 64u, 128u };
    for_subtests( combinations( pointer_widths, widths ), [ & ]( u32 bits, u32 width )
    {
        FastPathsFixture f( bits );
        const auto address = f.allocate( 32 );
        const auto x = f.ctx.fresh( "word", f.ctx.bv_sort( width ) );
        const auto word = x + f.ctx.bv_zero( width );

        SYMSALA_CHECK( !word.identical( word.simplify() ) );
        f.store_array_extracts( address, word, f.ctx.TRUE );
        SYMSALA_CHECK( f.load( address, width / 8 ).identical( word ) );

        auto spec = f.load_spec( width / 8 );
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        const auto fallback = f.ctx.bv_zero( width );
        spec.enable = enable;
        spec.fallback = fallback;
        const auto loaded = f.accept( f.state,
            f.memory.load( std::move( f.state ), address, spec ) );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = loaded,
            .expected = ite( enable, word, fallback )
        } );
    } );
}

SYMSALA_TEST( array_scalar_checks_every_byte_initialization )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        FastPathsFixture f( bits );
        const auto address = f.allocate( 16 );
        const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 64 ) ) + f.ctx.bv_zero( 64 );
        const auto initialized = f.ctx.fresh( "initialized", f.ctx.bool_sort() );
        f.store_array_extracts( address, word, initialized );
        auto step = f.memory.load( std::move( f.state ), address, f.load_spec( 8 ) );

        SYMSALA_CHECK( step.size() == 2 );
        SYMSALA_CHECK( step[ 0 ].is_fault() );
        SYMSALA_CHECK( step[ 0 ].fault().kind == mem::FaultKind::Uninitialized );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = step[ 0 ].guard,
            .expected = !initialized
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = step[ 1 ].guard,
            .expected = initialized
        } );
        SYMSALA_CHECK( f.success( step, 1 ).value().identical( word ) );
        f.state = std::move( step[ 1 ].state() );

        const auto base = *address.simplify().numeral_u64();
        for ( u64 i = 1; i < 8; ++i )
        {
            f.storage().array().write( f.pointer( base + i ),
                { word.extract( i * 8 + 7, i * 8 ), f.ctx.TRUE } );
        }

        f.storage().array().write( f.pointer( base ),
            { word.extract( 7, 0 ), f.ctx.FALSE } );
        auto failed = f.memory.load( std::move( f.state ), address, f.load_spec( 8 ) );
        f.check_fault( {
            .step = failed,
            .expected = mem::FaultKind::Uninitialized
        } );
    } );
}

SYMSALA_TEST( array_scalar_partial_loads_and_mismatched_origins )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        FastPathsFixture f( bits );
        const auto address = f.allocate( 16 );
        const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 64 ) );
        f.store_array_extracts( address, word, f.ctx.TRUE );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = word.extract( 31, 0 )
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( f.offset( address, 4 ), 4 ),
            .expected = word.extract( 63, 32 )
        } );

        const auto base = *address.simplify().numeral_u64();
        f.storage().array().write( f.pointer( base + 1 ),
            { word.extract( 7, 0 ), f.ctx.TRUE } );
        const auto changed = f.load( address, 8 );

        SYMSALA_CHECK( !changed.identical( word ) );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = changed,
            .expected = concat( word.extract( 63, 16 ),
                concat( word.extract( 7, 0 ), word.extract( 7, 0 ) ) )
        } );
    } );
}

SYMSALA_TEST( repeated_array_reads )
{
    const std::array modes = { false, true };

    for_subtests( combinations( pointer_widths, modes ),
        [ & ]( u32 bits, bool symbolic )
    {
        BackendFaultFixture f;

        mem::ArrayStorage storage( f.ctx, bits );
        const auto concrete = f.ctx.bv_val( 7, bits );
        const auto index = symbolic
            ? f.ctx.fresh( "index", f.ctx.bv_sort( bits ) ) : concrete;
        const auto byte = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
        storage.write( concrete, { byte, f.ctx.TRUE } );
        const auto first = storage.read( index );
        f.faults.stage = QueryStage::Make;
        const auto second = storage.read( index );

        SYMSALA_CHECK( first.value.identical( second.value ) );
        SYMSALA_CHECK( first.initialized.identical( second.initialized ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.stage,
            .expected = QueryStage::Make,
        } );
        f.faults.stage = QueryStage::None;
        storage.write( concrete, { f.ctx.bv_val( 42, 8 ), f.ctx.TRUE } );
        SYMSALA_CHECK_EQUAL( {
            .actual = storage.read( concrete ).value.numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( cache_copy_isolation )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        BackendFaultFixture f;

        mem::ArrayStorage parent( f.ctx, bits );
        const auto index = f.ctx.bv_val( 9, bits );
        parent.write( index, { f.ctx.bv_val( 17, 8 ), f.ctx.TRUE } );
        const auto before = parent.read( index );
        auto child = parent;
        f.faults.stage = QueryStage::Make;
        SYMSALA_CHECK( child.read( index ).value.identical( before.value ) );
        f.faults.stage = QueryStage::None;
        child.write( index, { f.ctx.bv_val( 23, 8 ), f.ctx.TRUE } );

        SYMSALA_CHECK_EQUAL( {
            .actual = parent.read( index ).value.numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.read( index ).value.numeral_u64(),
            .expected = 23u,
        } );
        parent = child;
        child.write( index, { f.ctx.bv_val( 99, 8 ), f.ctx.FALSE } );
        SYMSALA_CHECK_EQUAL( {
            .actual = parent.read( index ).value.numeral_u64(),
            .expected = 23u,
        } );
        SYMSALA_CHECK( child.read( index ).initialized.is_false() );
    } );
}

SYMSALA_TEST( cache_mutation_invalidation )
{
    const std::array operations = { 0u, 1u, 2u, 3u };

    for_subtests( combinations( pointer_widths, operations ),
        [ & ]( u32 bits, u32 operation )
    {
        BackendFaultFixture f;

        mem::ArrayStorage storage( f.ctx, bits );
        const auto index = f.ctx.bv_val( 8, bits );
        const auto source = f.ctx.bv_val( 16, bits );
        const auto count = f.ctx.bv_val( 1, bits );
        storage.write( index, { f.ctx.bv_val( 17, 8 ), f.ctx.TRUE } );
        storage.write( source, { f.ctx.bv_val( 42, 8 ), f.ctx.FALSE } );
        storage.read( index );
        if ( operation == 0 )
            storage.fill( index, count, { f.ctx.bv_val( 42, 8 ), f.ctx.FALSE } );
        else if ( operation == 1 )
            storage.copy( index, source, count );
        else if ( operation == 2 )
            storage.symbolize( index, count );
        else
        {
            const auto symbolic = f.ctx.fresh( "index", f.ctx.bv_sort( bits ) );
            const auto forced = symbolic & f.ctx.bv_zero( bits );
            storage.write( forced + index, { f.ctx.bv_val( 42, 8 ), f.ctx.FALSE } );
        }
        const auto after = storage.read( index );

        if ( operation == 2 )
        {
            SYMSALA_CHECK( after.initialized.is_true() );
            SYMSALA_CHECK( !after.value.is_numeral() );
        }
        else
        {
            SYMSALA_CHECK( after.initialized.is_false() );
            SYMSALA_CHECK_EQUAL( {
                .actual = after.value.numeral_u64(),
                .expected = 42u,
            } );
        }
    } );
}

SYMSALA_TEST( cache_collision_and_validation )
{
    BackendFaultFixture f;

    mem::ArrayStorage storage( f.ctx, 64 );
    const auto zero = f.ctx.bv_val( 0, 64 );
    const auto collision = f.ctx.bv_val( 64, 64 );
    storage.write( zero, { f.ctx.bv_val( 17, 8 ), f.ctx.TRUE } );
    storage.write( collision, { f.ctx.bv_val( 42, 8 ), f.ctx.FALSE } );
    storage.read( zero );
    storage.read( collision );
    f.faults.stage = QueryStage::Make;
    SYMSALA_CHECK_THROWS_AS( smt::BackendFailure,
        storage.read( zero ) );
    f.faults.stage = QueryStage::Make;
    SYMSALA_CHECK( storage.read( collision ).initialized.is_false() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        storage.read( f.ctx.bv_val( 64, 32 ) ) );
    smt::Context other( smt::ProviderKind::Z3 );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        storage.read( other.terms().bv_val( 64, 64 ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        storage.read( f.ctx.TRUE ) );
}

SYMSALA_TEST( concrete_writes_keep_unrelated_cache_facts )
{
    BackendFaultFixture f;
    mem::ArrayStorage storage( f.ctx, 64 );
    const auto first = f.ctx.bv_val( 1, 64 );
    const auto second = f.ctx.bv_val( 2, 64 );
    storage.write( first, { f.ctx.bv_val( 17, 8 ), f.ctx.TRUE } );
    auto sibling = storage;
    storage.write( second, { f.ctx.bv_val( 42, 8 ), f.ctx.TRUE } );

    f.faults.stage = QueryStage::Make;
    SYMSALA_CHECK( storage.read( first ).value.numeral_u64() == 17 );
    SYMSALA_CHECK( storage.read( second ).value.numeral_u64() == 42 );
    SYMSALA_CHECK( sibling.read( second ).initialized.is_false() );
    SYMSALA_CHECK( sibling.read( first ).value.numeral_u64() == 17 );
    f.faults.stage = QueryStage::None;
}

SYMSALA_TEST( failed_small_fill_keeps_roots_and_cache_valid )
{
    BackendFaultFixture f;
    mem::ArrayStorage storage( f.ctx, 64 );
    const auto first = f.ctx.bv_val( 5, 64 );
    const auto second = f.ctx.bv_val( 6, 64 );
    const auto count = f.ctx.bv_val( 2, 64 );
    const mem::StorageByte byte{ f.ctx.bv_val( 42, 8 ), f.ctx.FALSE };
    storage.write( first, { f.ctx.bv_val( 17, 8 ), f.ctx.TRUE } );

    f.faults.stage = QueryStage::Make;
    f.faults.skip = 3;
    SYMSALA_CHECK_THROWS_AS( smt::BackendFailure, storage.fill( first, count, byte ) );
    f.faults.stage = QueryStage::Make;
    SYMSALA_CHECK( storage.read( first ).value.numeral_u64() == 17 );
    SYMSALA_CHECK( storage.read( first ).initialized.is_true() );
    SYMSALA_CHECK( storage.read( second ).initialized.is_false() );
    f.faults.stage = QueryStage::None;
}

SYMSALA_TEST( failed_write_keeps_cache_valid )
{
    BackendFaultFixture f;

    mem::ArrayStorage storage( f.ctx, 64 );
    const auto index = f.ctx.bv_val( 5, 64 );
    const auto byte = f.ctx.bv_val( 17, 8 );
    storage.write( index, { byte, f.ctx.TRUE } );
    storage.read( index );
    f.faults.stage = QueryStage::Make;
    f.faults.skip = 1;

    SYMSALA_CHECK_THROWS_AS( smt::BackendFailure,
        storage.write( index, { byte, f.ctx.FALSE } ) );

    f.faults.stage = QueryStage::Make;
    SYMSALA_CHECK( storage.read( index ).initialized.is_true() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.stage,
        .expected = QueryStage::Make,
    } );
}

SYMSALA_TEST( native_scalar_matches_array )
{
    const std::array sizes = { 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u };
    const std::array offsets = { 0u, 1u, 254u, 255u };

    for_subtests( combinations( pointer_widths, sizes, offsets ),
        [ & ]( u32 bits, u32 bytes, u32 offset )
    {
        FastPathsFixture f( bits );

        const auto allocation = f.allocate( 300 );
        const auto address = f.offset( allocation, offset );
        const auto expected = f.ctx.bv_val( 0xfedcba9876543210ULL, bytes * 8 );
        f.store( address, expected );
        auto native = f.memory.fork( f.state );
        auto generic = f.memory.fork( f.state );
        f.storage( generic ).promote();
        const auto raw = *address.simplify().numeral_u64();
        SYMSALA_CHECK( f.storage( native ).read_native( raw, bytes ) );
        for ( u32 i = 0; i < bytes; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.storage( native ).read( raw + i ).value.numeral_u64(),
                .expected = opt< u64 >( ( 0xfedcba9876543210ULL >> ( i * 8 ) ) & 0xff )
            } );
        }
        const auto fast_step = f.memory.load(
            std::move( native ), address, f.load_spec( bytes ) );
        const auto generic_step = f.memory.load( std::move( generic ),
            address, f.load_spec( bytes ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = fast_step.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( fast_step[ 0 ].is_success() );
        SYMSALA_CHECK( generic_step[ 0 ].is_success() );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = fast_step[ 0 ].value(),
            .expected = generic_step[ 0 ].value(),
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = fast_step[ 0 ].value(),
            .expected = expected,
        } );
    } );
}

SYMSALA_TEST( guarded_scalar_and_low_bit )
{
    const std::array modes = { 0u, 1u, 2u };
    const std::array low_bits = { false, true };

    for_subtests( combinations( pointer_widths, modes, low_bits ),
        [ & ]( u32 bits, u32 mode, bool low_bit )
    {
        FastPathsFixture f( bits );

        const auto address = f.allocate( 1 );
        f.store( address, f.ctx.bv_val( 0xff, 8 ) );
        const auto enable = mode == 2
            ? f.ctx.fresh( "enabled", f.ctx.bool_sort() )
            : f.ctx.bool_val( mode != 0 );
        auto spec = f.load_spec( 1 );
        spec.enable = enable;
        spec.access.value_bits = low_bit ? 1 : 8;
        spec.access.sub_byte = low_bit ? mem::SubBytePolicy::LowBit
            : mem::SubBytePolicy::ByteMultiple;
        const auto fallback = f.ctx.bv_zero( low_bit ? 1 : 8 );
        spec.fallback = fallback;
        const auto actual = FastPathsFixture::accept( f.state,
            f.memory.load( std::move( f.state ), address, spec ) );
        const auto expected = ite( enable,
            f.ctx.bv_val( low_bit ? 1 : 0xff, low_bit ? 1 : 8 ), fallback );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = actual,
            .expected = expected,
        } );
    } );
}

SYMSALA_TEST( scalar_checks_precede_fast_path )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        FastPathsFixture f( bits );

        const auto denied = f.allocate_with_permissions( 8, { .read = false } );
        const auto raw = *denied.numeral_u64();
        SYMSALA_CHECK( f.storage().read_native( raw, 8 ) );

        const auto failed = f.memory.load(
            f.memory.fork( f.state ), denied, f.load_spec( 8 ) );

        f.check_fault( {
            .step = failed,
            .expected = mem::FaultKind::PermissionDenied,
        } );
        const auto address = f.allocate( 8 );
        auto spec = f.load_spec( 4 );
        spec.access.alignment = 4;
        const auto unaligned = f.offset( address, 1 );
        const auto alignment = f.memory.load(
            f.memory.fork( f.state ), unaligned, spec );

        f.check_fault( {
            .step = alignment,
            .expected = mem::FaultKind::Misaligned,
        } );

        f.deallocate( address );
        const auto lifetime = f.memory.load(
            f.memory.fork( f.state ), address, f.load_spec( 8 ) );

        f.check_fault( {
            .step = lifetime,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( sparse_copy_matches_snapshot )
{
    const std::array offsets = { 0u, 5u, 255u };
    const std::array sizes = { 256u, 257u, 513u, 800u };
    const std::array distances = { 1u, 255u, 256u, 512u, 2048u };
    const std::array directions = { false, true };

    for_subtests( combinations( offsets, sizes, distances, directions ),
        [ & ]( u32 offset, u32 length, u32 distance, bool backward )
    {
        FastPathsFixture f( 64 );

        mem::SparsePageStorage pages;
        const u64 source = 4096 + offset;
        const u64 destination = backward ? source + distance : source - distance;
        for ( u32 i = 0; i < length; ++i )
            pages.write( destination + i, mem::Byte( u8( 0xee ) ) );
        const auto symbolic = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
        for ( u32 i = 0; i < length; ++i )
        {
            if ( i % 11 == 0 )
                pages.write( source + i, mem::Byte( symbolic ) );
            else if ( i % 3 != 0 )
                pages.write( source + i, mem::Byte( u8( i % 251 ) ) );
            else
                pages.write( source + i, mem::Byte{} );
        }
        auto parent = pages;
        std::vector< mem::Byte > snapshot;
        for ( u32 i = 0; i < length; ++i )
            snapshot.push_back( pages.read( source + i ) );
        const auto low = std::min( source, destination ) - 1;
        const auto high = std::max( source, destination ) + length + 1;

        pages.copy( destination, source, length );

        for ( u64 address = low; address < high; ++address )
        {
            const auto expected = address >= destination && address - destination < length
                ? snapshot[ address - destination ] : parent.read( address );
            f.check_same_byte( {
                .actual = pages.read( address ),
                .expected = expected,
            } );
        }
        f.check_same_byte( {
            .actual = parent.read( source ),
            .expected = snapshot[ 0 ],
        } );
    } );
}

SYMSALA_TEST( shared_pages_detach )
{
    FastPathsFixture f( 64 );

    mem::SparsePageStorage pages;
    pages.write( 0, mem::Byte( u8( 17 ) ) );
    pages.copy( 512, 0, 256 );

    SYMSALA_CHECK( pages.read( 512 ).concrete() == 17 );
    pages.write( 512, mem::Byte( u8( 23 ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( 0 ).concrete(),
        .expected = 17u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( 512 ).concrete(),
        .expected = 23u,
    } );
}

SYMSALA_TEST( last_address_page_copy )
{
    mem::SparsePageStorage pages;

    constexpr auto max = std::numeric_limits< u64 >::max();
    pages.write( max - 511, mem::Byte( u8( 17 ) ) );
    pages.write( max - 256, mem::Byte( u8( 23 ) ) );
    pages.copy( max - 255, max - 511, 256 );

    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( max - 255 ).concrete(),
        .expected = 17u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( max ).concrete(),
        .expected = 23u,
    } );
}

// Memory-level regressions for tests/todo/memory. These do not replace the
// still-deferred full executor, call scheduling, and native replay checks.
SYMSALA_TEST( indexed_word_store )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto input = f.ctx.fresh( "input", f.ctx.bv_sort( 32 ) );
        const auto index = input & f.ctx.bv_val( 3, 32 );
        const auto wide = bits == 32 ? index : zext( index, 32 );
        const auto base = f.allocate( 16 );
        const auto address = base + wide * f.pointer( 4 );
        f.install( f.memory.store( f.memory.fork( f.state ),
            address, input, f.store_spec( 4 ) ) );
        const auto first = f.install( f.memory.load( f.memory.fork( f.state ),
            base, f.load_spec( 4 ) ) );
        const auto third = f.install( f.memory.load( f.memory.fork( f.state ),
            f.offset( base, 8 ), f.load_spec( 4 ) ) );

        f.check_equivalent( {
            .actual = first,
            .expected = ite( index == f.ctx.bv_zero( 32 ), input, f.ctx.bv_zero( 32 ) ),
        } );
        f.check_equivalent( {
            .actual = third,
            .expected = ite( index == f.ctx.bv_val( 2, 32 ), input, f.ctx.bv_zero( 32 ) ),
        } );
        const auto goal = first == f.ctx.bv_zero( 32 ) && third == f.ctx.bv_val( 42, 32 );
        f.check_possible( goal );
        f.check_possible( goal && input != f.ctx.bv_val( 42, 32 ), false );
    } );
}

SYMSALA_TEST( indexed_byte_initialization )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto input = f.ctx.fresh( "input", f.ctx.bv_sort( 32 ) );
        const auto index = input & f.ctx.bv_val( 3, 32 );
        const auto wide = bits == 32 ? index : zext( index, 32 );
        const auto base = f.allocate( 4, mem::StorageDuration::Stack,
            mem::InitialContents::Uninitialized );
        const auto address = base + wide;
        const auto byte = extract( input, 7, 0 );
        f.install( f.memory.store( f.memory.fork( f.state ),
            address, byte, f.store_spec( 1 ) ) );
        auto step = f.memory.load( f.memory.fork( f.state ), address, f.load_spec( 1 ) );

        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::Uninitialized ),
            .expected = f.ctx.FALSE,
        } );
        const auto value = f.install( std::move( step ) );
        f.check_equivalent( {
            .actual = value,
            .expected = byte,
        } );
        f.check_possible( value == f.ctx.bv_val( 42, 8 ) );
        const auto next = ( wide + f.pointer( 1 ) ) & f.pointer( 3 );
        const auto untouched = f.memory.load( f.memory.fork( f.state ),
            base + next, f.load_spec( 1 ) );
        f.check_equivalent( {
            .actual = f.fault_guard( untouched, mem::FaultKind::Uninitialized ),
            .expected = f.ctx.TRUE,
        } );
    } );
}

SYMSALA_TEST( symbolic_heap_update )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto input = f.ctx.fresh( "input", f.ctx.bv_sort( 32 ) );
        const auto index = input & f.ctx.bv_val( 3, 32 );
        const auto wide = bits == 32 ? index : zext( index, 32 );
        const auto base = f.allocate_symbolic( f.pointer( 4 ) + wide );
        const auto first_byte = extract( input, 7, 0 );
        f.install( f.memory.store( f.memory.fork( f.state ),
            base, first_byte, f.store_spec( 1 ) ) );
        const auto second_byte = extract( input + f.ctx.bv_val( 3, 32 ), 7, 0 );
        f.install( f.memory.store( f.memory.fork( f.state ),
            f.offset( base, 1 ), second_byte, f.store_spec( 1 ) ) );
        const auto first = f.install( f.memory.load( f.memory.fork( f.state ),
            base, f.load_spec( 1 ) ) );
        const auto second = f.install( f.memory.load( f.memory.fork( f.state ),
            f.offset( base, 1 ), f.load_spec( 1 ) ) );
        const auto result = zext( first, 24 ) + zext( second, 24 );
        f.install( f.memory.deallocate( f.memory.fork( f.state ), base ) );

        f.check_equivalent( {
            .actual = result,
            .expected = zext( first_byte, 24 ) + zext( second_byte, 24 ),
        } );
        f.check_possible( input == f.ctx.bv_val( 42, 32 )
            && result == f.ctx.bv_val( 87, 32 ) );
    } );
}

SYMSALA_TEST( huge_sparse_holes )
{
    mem::SparsePageStorage pages;

    constexpr u64 length = u64( 1 ) << 40;
    constexpr u64 destination = u64( 1 ) << 42;
    pages.write( 1, mem::Byte( u8( 17 ) ) );
    pages.write( length - 1, mem::Byte( u8( 23 ) ) );
    pages.write( destination + length / 2, mem::Byte( u8( 99 ) ) );
    pages.copy( destination, 0, length );

    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( destination + 1 ).concrete(),
        .expected = 17u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = pages.read( destination + length - 1 ).concrete(),
        .expected = 23u,
    } );
    SYMSALA_CHECK( pages.read( destination + length / 2 ).is_empty() );
}

} // namespace sala::sym::test
