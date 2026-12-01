#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/array_storage.hpp"
#include "fixture/array_reader.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( array_sorts_and_ops )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        const auto index = f.ctx.bv_sort( bits );
        const auto bytes = f.ctx.array_sort( index, f.ctx.bv_sort( 8 ) );
        const auto initialized = f.ctx.array_sort( index, f.ctx.bool_sort() );

        SYMSALA_CHECK_EQUAL( {
            .actual = bytes.index_width(),
            .expected = bits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bytes.elem_kind(),
            .expected = Expr::Kind::BV,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bytes.elem_width(),
            .expected = 8u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = initialized.elem_kind(),
            .expected = Expr::Kind::Bool,
        } );

        const auto x = f.symbolic_pointer();
        const auto y = f.symbolic_pointer();
        const auto zero = f.ctx.const_array( index, f.ctx.bv_val( 0, 8 ) );
        const auto stored = f.ctx.array_store( zero, x, f.ctx.bv_val( 42, 8 ) );
        const auto expected = ite( x == y, f.ctx.bv_val( 42, 8 ), f.ctx.bv_zero( 8 ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.ctx.array_select( stored, y ),
            .expected = expected,
        } );

        const auto flags = f.ctx.const_array( index, f.ctx.bool_val( false ) );
        const auto set = f.ctx.array_store( flags, x, f.ctx.bool_val( true ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.ctx.array_select( set, y ),
            .expected = x == y,
        } );

        const auto fresh = f.ctx.fresh( "bytes", bytes );

        SYMSALA_CHECK( f.ctx.array_select( fresh, x ).is_bv() );

        const auto fresh_flags = f.ctx.fresh( "initialized", initialized );

        SYMSALA_CHECK( f.ctx.array_select( fresh_flags, x ).is_bool() );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.ctx.simplify_select( stored, y ),
            .expected = expected
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.simplify_select( stored, f.ctx.bv_val( 0, 16 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.simplify_select( x, y ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.array_select( stored, f.ctx.bv_val( 0, 16 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.array_store( stored, x, f.ctx.bool_val( true ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.array_store( stored, x, f.ctx.bv_val( 0, 16 ) ) );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto foreign = other.terms().bv_val( 0, bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.simplify_select( stored, foreign ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.array_select( stored, foreign ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.ctx.const_array( index, foreign ) );
    } );
}

SYMSALA_TEST( derived_cache_shared_eviction_and_symbolic_aliases )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );
        mem::ArrayStorage storage( f.ctx, bits );
        const auto one = f.ctx.bv_val( 1, bits );
        const auto two = f.ctx.bv_val( 2, bits );
        storage.write( one, { f.ctx.bv_val( 17, 8 ), f.ctx.TRUE } );
        auto sibling = storage;

        Expr symbolic;
        for ( unsigned attempt = 0; attempt < 4096; ++attempt )
        {
            auto candidate = f.ctx.fresh( "cache_index", f.ctx.bv_sort( bits ) );
            if ( candidate.identity_hash() % 64 == 1 )
            {
                symbolic = std::move( candidate );
                break;
            }
        }
        SYMSALA_CHECK( symbolic.valid() );
        storage.read( symbolic );
        SYMSALA_CHECK( sibling.read( one ).value.numeral_u64() == 17 );
        storage.read( symbolic );

        storage.write( two, { f.ctx.bv_val( 42, 8 ), f.ctx.TRUE } );
        const auto selected = storage.read( symbolic );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = selected.value,
            .expected = ite( symbolic == one, f.ctx.bv_val( 17, 8 ),
                ite( symbolic == two, f.ctx.bv_val( 42, 8 ), f.ctx.bv_zero( 8 ) ) )
        } );

        storage.write( symbolic, { f.ctx.bv_val( 99, 8 ), f.ctx.TRUE } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = storage.read( one ).value,
            .expected = ite( symbolic == one,
                f.ctx.bv_val( 99, 8 ), f.ctx.bv_val( 17, 8 ) )
        } );
        SYMSALA_CHECK( sibling.read( two ).initialized.is_false() );
    } );
}

SYMSALA_TEST( derived_cache_copy_snapshots_and_collisions )
{
    const std::array destinations = { 0u, 1u, 64u };
    for_subtests( combinations( pointer_widths, destinations ),
        [ & ]( u32 bits, unsigned destination )
    {
        ArrayStorageFixture f( bits );
        mem::ArrayStorage storage( f.ctx, bits );
        for ( unsigned i = 0; i < 40; ++i )
            storage.write( f.ctx.bv_val( i, bits ),
                { f.ctx.bv_val( i + 1, 8 ), f.ctx.bool_val( i % 3 != 0 ) } );
        const auto before = storage;
        const unsigned source = destination == 0 ? 1 : 0;
        storage.copy( destination, source, 24 );
        for ( unsigned i = 0; i < 24; ++i )
        {
            const auto byte = storage.read( f.ctx.bv_val( destination + i, bits ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = byte.value.numeral_u64(),
                .expected = source + i + 1
            } );
            
            const bool initialized = ( source + i ) % 3 != 0;
            SYMSALA_CHECK( initialized
                ? byte.initialized.is_true()
                : byte.initialized.is_false() );
            SYMSALA_CHECK( before.read( f.ctx.bv_val( i, bits ) )
                .value.numeral_u64() == i + 1 );
        }
    } );
}

SYMSALA_TEST( derived_cache_nonwrapping_ranges_and_selective_fill )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );
        mem::ArrayStorage storage( f.ctx, bits );
        const auto zero = f.ctx.bv_val( 0, bits );
        const auto end = f.ctx.bv_val( f.memory.layout().max() - 1, bits );
        storage.write( zero, { f.ctx.bv_val( 99, 8 ), f.ctx.TRUE } );
        storage.fill( end, f.ctx.bv_val( 4, bits ), { f.ctx.bv_val( 7, 8 ), f.ctx.FALSE } );
        SYMSALA_CHECK( storage.read( zero ).value.numeral_u64() == 99 );
        storage.copy( end, zero, f.ctx.bv_val( 4, bits ) );
        SYMSALA_CHECK( storage.read( zero ).value.numeral_u64() == 99 );

        storage.fill( f.ctx.bv_val( 8, bits ), f.ctx.bv_val( 2, bits ),
            { f.ctx.bv_val( 42, 8 ), f.ctx.FALSE } );
        const auto before = storage;
        storage.symbolize( f.ctx.bv_val( 8, bits ), f.ctx.bv_val( 1, bits ) );
        SYMSALA_CHECK( !storage.read( f.ctx.bv_val( 8, bits ) ).value.is_numeral() );
        SYMSALA_CHECK( storage.read( f.ctx.bv_val( 8, bits ) ).initialized.is_true() );
        SYMSALA_CHECK( storage.read( f.ctx.bv_val( 9, bits ) ).value.numeral_u64() == 42 );
        SYMSALA_CHECK( storage.read( f.ctx.bv_val( 9, bits ) ).initialized.is_false() );
        SYMSALA_CHECK( before.read( f.ctx.bv_val( 8, bits ) ).initialized.is_false() );
    } );
}

SYMSALA_TEST( specialized_select_store_and_lambda_fallbacks )
{
    ArrayReaderFixture f;
    auto &ctx = f.ctx;
    const auto i = ctx.bv_const( "i", 32 );
    const auto x = ctx.bv_const( "x", 32 );
    const auto zero = z3::const_array( ctx.bv_sort( 32 ), ctx.bv_val( 0, 8 ) );
    const auto stored = z3::store( z3::store( zero, ctx.bv_val( 5, 32 ), ctx.bv_val( 42, 8 ) ),
        ctx.bv_val( 7, 32 ), ctx.bv_val( 99, 8 ) );
    const auto symbolic = z3::store( stored, x, ctx.bv_val( 17, 8 ) );
    const auto guard = ctx.bool_const( "guard" );
    const auto conditional = z3::lambda( i, z3::ite( guard,
        z3::select( symbolic, i ), z3::select( stored, i ) ) );
    for ( const auto address : { 0u, 5u, 7u } )
    {
        const auto index = ctx.bv_val( address, 32 );
        f.check( stored, index );
        f.check( symbolic, index );
        f.check( conditional, index );
    }
    f.check( conditional, x );

    const auto flags = z3::const_array( ctx.bv_sort( 32 ), ctx.bool_val( false ) );
    f.check( z3::store( flags, x, ctx.bool_val( true ) ), ctx.bv_val( 5, 32 ) );
}

SYMSALA_TEST( specialized_select_preserves_outer_lambda_bindings )
{
    ArrayReaderFixture f;
    auto &ctx = f.ctx;
    const auto i = ctx.bv_const( "i", 32 );
    const auto j = ctx.bv_const( "j", 32 );
    const auto index = ctx.bv_val( 5, 32 );
    const auto inner = z3::lambda( j,
        z3::ite( j == i, ctx.bv_val( 42, 8 ), ctx.bv_val( 7, 8 ) ) );
    const auto outer = z3::lambda( i, z3::ite( i == index,
        z3::select( inner, i ), ctx.bv_val( 0, 8 ) ) );
    f.check( outer, index );
    SYMSALA_CHECK( f.reader.select( outer, index ).simplify().get_numeral_uint() == 42 );

    // The same #0 node is bound inside identity but free in history's index.
    // Seeing it at a deeper binder depth cannot prove it closed at depth zero.
    const auto identity = z3::lambda( j, j );
    const auto history = z3::store( z3::const_array( ctx.bv_sort( 32 ), ctx.bv_val( 0, 32 ) ),
        i, z3::select( identity, ctx.bv_val( 3, 32 ) ) );
    const auto mixed = z3::lambda( i, z3::ite( i == index,
        z3::select( history, i ), ctx.bv_val( 0, 32 ) ) );
    f.check( mixed, index );
    SYMSALA_CHECK( f.reader.select( mixed, index ).simplify().get_numeral_uint() == 3 );
}

SYMSALA_TEST( specialized_select_closed_roots_and_cache_eviction )
{
    ArrayReaderFixture f;
    auto &ctx = f.ctx;
    const auto i = ctx.bv_const( "i", 32 );
    const auto j = ctx.bv_const( "j", 32 );
    for ( unsigned value = 0; value < 12; ++value )
    {
        const auto source = z3::lambda( j, j + ctx.bv_val( value, 32 ) );
        const auto copied = z3::lambda( i, z3::ite( z3::ult( i, ctx.bv_val( 16, 32 ) ),
            z3::select( source, i ), ctx.bv_val( 0, 32 ) ) );
        for ( const auto address : { 5u, 20u } )
            f.check( copied, ctx.bv_val( address, 32 ) );
    }
}

SYMSALA_TEST( exact_symbolic_ranges )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        auto &ctx = f.ctx;

        const auto start = f.symbolic_pointer();
        const auto length = ctx.fresh( "length", ctx.bv_sort( 8 ) );
        const auto index = f.symbolic_pointer();
        const auto zero = ctx.const_array(
            ctx.bv_sort( bits ), ctx.bv_zero( 8 ) );
        const auto filled = ctx.range_fill(
            zero, start, length, ctx.bv_val( 42, 8 ), 1 );
        const auto inside = uge( index, start ) && ult(
            zext( index, 1 ) - zext( start, 1 ),
            zext( length, bits + 1 - length.width() ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( filled, index ),
            .expected = ite( inside, ctx.bv_val( 42, 8 ), ctx.bv_zero( 8 ) ),
        } );

        const auto flags = ctx.const_array( ctx.bv_sort( bits ), ctx.FALSE );
        const auto set = ctx.range_fill( flags, start, length, ctx.TRUE );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( set, index ),
            .expected = inside,
        } );

        const auto source = ctx.fresh( "source", zero.sort() );
        const auto src = f.symbolic_pointer();
        const auto copied = ctx.range_copy( zero, source, length, start, src, 0 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( copied, index ),
            .expected = ite( inside,
                select( source, src + ( index - start ) ),
                ctx.bv_zero( 8 ) ),
        } );

        const auto copied_flags = ctx.range_copy( flags, set, length, start, start );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( copied_flags, index ),
            .expected = inside,
        } );

        const auto wrapped_source = ctx.range_copy( zero, source,
            ctx.bv_val( 2, 8 ), ctx.bv_zero( bits ), ctx.bv_ones( bits ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( wrapped_source, ctx.bv_val( 1, bits ) ),
            .expected = select( source, ctx.bv_zero( bits ) ),
        } );

        const auto empty = ctx.range_fill(
            source, start, ctx.bv_zero( 128 ), ctx.bv_zero( 8 ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( empty, index ),
            .expected = select( source, index ),
        } );

        const auto empty_copy = ctx.range_copy(
            source, zero, ctx.bv_zero( 8 ), start, src );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( empty_copy, index ),
            .expected = select( source, index ),
        } );

        const auto huge = ctx.range_fill( zero, ctx.bv_val( 1, bits ),
            ctx.bv_ones( 128 ), ctx.bv_val( 7, 8 ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( huge, index ),
            .expected = ite( index == ctx.bv_zero( bits ),
                ctx.bv_zero( 8 ), ctx.bv_val( 7, 8 ) ),
        } );

        const auto end = ctx.range_fill( zero, ctx.bv_ones( bits ),
            ctx.bv_val( 2, 8 ), ctx.bv_val( 9, 8 ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( end, ctx.bv_zero( bits ) ),
            .expected = ctx.bv_zero( 8 ),
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = select( end, ctx.bv_ones( bits ) ),
            .expected = ctx.bv_val( 9, 8 ),
        } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            ctx.range_fill( zero, start, length, ctx.TRUE ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            ctx.range_fill( zero, ctx.bv_zero( 16 ), length,
                ctx.bv_zero( 8 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            ctx.range_copy( zero, ctx.const_array(
                ctx.bv_sort( bits ), ctx.FALSE ), length, start, src ) );

        smt::Context other( smt::ProviderKind::Z3 );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            ctx.range_copy( zero, source,
                other.terms().bv_zero( 8 ), start, src ) );
    } );
}

SYMSALA_TEST( range_snapshots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        mem::ArrayStorage storage( f.ctx, bits );
        for ( u64 i = 0; i < 4; ++i )
            storage.write( f.pointer( i ), f.byte( 10 + i, i != 1 ) );

        const auto before = storage;
        storage.copy( f.pointer( 1 ), f.pointer( 0 ), f.ctx.bv_val( 3, 8 ) );

        f.check_byte( {
            .actual = storage.read( f.pointer( 1 ) ),
            .expected = f.byte( 10 ),
        } );
        f.check_byte( {
            .actual = storage.read( f.pointer( 2 ) ),
            .expected = f.byte( 11, false ),
        } );
        f.check_byte( {
            .actual = storage.read( f.pointer( 3 ) ),
            .expected = f.byte( 12 ),
        } );
        f.check_byte( {
            .actual = before.read( f.pointer( 3 ) ),
            .expected = f.byte( 13 ),
        } );

        storage.copy( 0, 1, 3 );

        f.check_byte( {
            .actual = storage.read( f.pointer( 0 ) ),
            .expected = f.byte( 10 ),
        } );
        f.check_byte( {
            .actual = storage.read( f.pointer( 1 ) ),
            .expected = f.byte( 11, false ),
        } );
        f.check_byte( {
            .actual = storage.read( f.pointer( 2 ) ),
            .expected = f.byte( 12 ),
        } );

        const auto length = f.symbolic_pointer( "fill_length" );
        storage.fill( f.pointer( 1 ), length, f.byte( 99, false ) );
        const auto changed = length != f.pointer( 0 );

        f.check_byte( {
            .actual = storage.read( f.pointer( 1 ) ),
            .expected = {
                .value = ite( changed,
                    f.ctx.bv_val( 99, 8 ),
                    f.ctx.bv_val( 11, 8 ) ),
                .initialized = f.ctx.FALSE,
            },
        } );
        f.check_byte( {
            .actual = storage.read( f.pointer( 0 ) ),
            .expected = f.byte( 10 ),
        } );

        const auto snapshot = storage;

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            storage.fill( f.pointer( 0 ), length,
                { f.ctx.bv_val( 7, 8 ), f.ctx.bv_zero( 8 ) } ) );
        f.check_byte( {
            .actual = storage.read( f.pointer( 1 ) ),
            .expected = {
                .value = snapshot.read( f.pointer( 1 ) ).value,
                .initialized = snapshot.read( f.pointer( 1 ) ).initialized,
            },
        } );
    } );
}

SYMSALA_TEST( byte_accessors )
{
    ArrayStorageFixture f( 64 );

    mem::Byte byte;

    SYMSALA_CHECK_EQUAL( {
        .actual = byte.kind(),
        .expected = mem::ByteKind::Empty,
    } );
    SYMSALA_CHECK( byte.is_empty() );
    SYMSALA_CHECK( !byte.is_concrete() && !byte.is_symbolic() );
    SYMSALA_CHECK_THROWS_AS( exc::Error, byte.concrete() );
    SYMSALA_CHECK_THROWS_AS( exc::Error, byte.symbolic() );

    byte = u8( 255 );

    SYMSALA_CHECK_EQUAL( {
        .actual = byte.kind(),
        .expected = mem::ByteKind::Concrete,
    } );
    SYMSALA_CHECK( byte.is_concrete() );
    SYMSALA_CHECK( !byte.is_empty() && !byte.is_symbolic() );
    SYMSALA_CHECK_EQUAL( {
        .actual = byte.concrete(),
        .expected = 255u,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error, byte.symbolic() );

    const auto value = f.ctx.fresh( "byte", f.ctx.bv_sort( 8 ) );
    byte = value;

    SYMSALA_CHECK_EQUAL( {
        .actual = byte.kind(),
        .expected = mem::ByteKind::Symbolic,
    } );
    SYMSALA_CHECK( byte.is_symbolic() );
    SYMSALA_CHECK( !byte.is_empty() && !byte.is_concrete() );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = byte.symbolic(),
        .expected = value,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error, byte.concrete() );

    const auto copy = byte;
    byte = mem::Byte{};

    SYMSALA_CHECK( byte.is_empty() );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = copy.symbolic(),
        .expected = value,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        mem::Byte( f.ctx.bv_val( 0, 16 ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        mem::Byte( Expr{} ) );
}

SYMSALA_TEST( storage_accessors )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        auto &storage = f.storage();
        const auto &view = std::as_const( storage );

        SYMSALA_CHECK_EQUAL( {
            .actual = storage.kind(),
            .expected = mem::ByteStorageKind::Pages,
        } );
        SYMSALA_CHECK( storage.is_pages() && !storage.is_array() );

        storage.pages().write( 4, u8( 42 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = view.pages().read( 4 ).concrete(),
            .expected = 42u,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            storage.array() );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            view.array() );

        storage.promote();

        SYMSALA_CHECK_EQUAL( {
            .actual = storage.kind(),
            .expected = mem::ByteStorageKind::Array,
        } );
        SYMSALA_CHECK( storage.is_array() && !storage.is_pages() );

        f.check_byte( {
            .actual = view.array().read( f.pointer( 4 ) ),
            .expected = f.byte( 42 ),
        } );

        storage.array().write( f.pointer( 5 ), f.byte( 63 ) );

        f.check_byte( {
            .actual = storage.read( 5 ),
            .expected = f.byte( 63 ),
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            storage.pages() );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            view.pages() );
    } );
}

SYMSALA_TEST( promotion )
{
    for_pointer_widths( [ & ]( u32 bits )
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

        f.check_byte( {
            .actual = f.storage().read( 0 ),
            .expected = f.byte( 7 ),
        } );
        f.check_byte( {
            .actual = f.storage().read( 255 ),
            .expected = {
                .value = symbolic,
                .initialized = f.ctx.bool_val( true ),
            },
        } );
        f.check_byte( {
            .actual = f.storage().read( 256 ),
            .expected = f.byte( 9 ),
        } );
        f.check_byte( {
            .actual = f.storage().read( last ),
            .expected = f.byte( 11 ),
        } );
        f.check_byte( {
            .actual = f.storage().read( 512 ),
            .expected = f.byte( 0, false ),
        } );
        f.check_byte( {
            .actual = f.storage().read( 1024 ),
            .expected = f.byte( 0, false ),
        } );
        f.check_byte( {
            .actual = f.storage().read( last - 1 ),
            .expected = f.byte( 0, false ),
        } );

        auto &pages = f.storage( sibling );
        SYMSALA_CHECK( pages.is_pages() );

        f.storage().write( 255, u8( 17 ) );
        f.check_byte( {
            .actual = pages.read( 255 ),
            .expected = {
                .value = symbolic,
                .initialized = f.ctx.bool_val( true ),
            },
        } );

        pages.write( 256, u8( 19 ) );
        f.check_byte( {
            .actual = f.storage().read( 256 ),
            .expected = f.byte( 9 ),
        } );
    } );
}

SYMSALA_TEST( read_promotion )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        f.storage().write( 4, u8( 23 ) );
        f.check_byte( {
            .actual = f.storage().read( f.offset( f.pointer( 3 ), 1 ) ),
            .expected = f.byte( 23 ),
        } );
        SYMSALA_CHECK( f.storage().is_pages() );

        const auto address = f.symbolic_pointer();
        const auto cell = f.storage().read( address );
        const auto aliases = address == f.pointer( 4 );

        f.check_byte( {
            .actual = cell,
            .expected = {
                .value = ite( aliases,
                    f.ctx.bv_val( 23, 8 ),
                    f.ctx.bv_zero( 8 ) ),
                .initialized = aliases,
            },
        } );

        SYMSALA_CHECK( !f.storage().is_pages() );
    } );
}

SYMSALA_TEST( forked_array_roots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        f.storage().write( 8, u8( 31 ) );
        const auto address = f.symbolic_pointer();
        f.storage().write( address, f.byte( 47 ) );
        SYMSALA_CHECK( !f.storage().is_pages() );

        const auto aliases = address == f.pointer( 8 );

        f.check_byte( {
            .actual = f.storage().read( 8 ),
            .expected = {
                .value = ite( aliases, f.ctx.bv_val( 47, 8 ),
            f.ctx.bv_val( 31, 8 ) ),
                .initialized = f.ctx.bool_val( true ),
            },
        } );

        const auto elsewhere = address == f.pointer( 9 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.storage().read( 9 ).initialized,
            .expected = elsewhere,
        } );

        auto sibling = f.memory.fork( f.state );
        const auto old = f.storage().read( 8 );
        f.storage( sibling ).write( 8, u8( 63 ) );
        f.storage().write( 9, mem::Byte{} );

        f.check_byte( {
            .actual = f.storage().read( 8 ),
            .expected = {
                .value = old.value,
                .initialized = old.initialized,
            },
        } );
        f.check_byte( {
            .actual = f.storage( sibling ).read( 8 ),
            .expected = f.byte( 63 ),
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.storage( sibling ).read( 9 ).initialized,
            .expected = elsewhere,
        } );
    } );
}

SYMSALA_TEST( symbolic_initializedness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        const auto initialized = f.ctx.fresh( "initialized", f.ctx.bool_sort() );
        f.storage().write( f.pointer( 7 ), { f.ctx.bv_val( 81, 8 ), initialized } );
        SYMSALA_CHECK( !f.storage().is_pages() );

        f.check_byte( {
            .actual = f.storage().read( 7 ),
            .expected = {
                .value = f.ctx.bv_val( 81, 8 ),
                .initialized = initialized,
            },
        } );

        f.storage().copy( 8, 7, 1 );

        f.check_byte( {
            .actual = f.storage().read( 8 ),
            .expected = {
                .value = f.ctx.bv_val( 81, 8 ),
                .initialized = initialized,
            },
        } );
    } );
}

SYMSALA_TEST( copy_snapshots )
{
    const std::array backwards_cases = { false, true };

    for_subtests( combinations( pointer_widths, backwards_cases ),
        [ & ]( u32 bits, const auto backwards )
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

            f.check_byte( {
                .actual = f.storage().read( destination + i ),
                .expected = {
                    .value = old.value,
                    .initialized = old.initialized,
                },
            } );
        }

        const auto layout_max = f.memory.layout().max();
        f.storage().copy( destination, destination, 4 );
        f.storage().copy( layout_max, layout_max, 0 );
    } );
}

SYMSALA_TEST( invalid_input_atomicity )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        f.storage().write( 1, u8( 5 ) );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.storage().read( f.ctx.bv_val( 0, 16 ) ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.storage().write( f.symbolic_pointer(),
                { f.ctx.bv_val( 0, 16 ), f.ctx.bool_val( true ) } ) );

        smt::Context other( smt::ProviderKind::Z3 );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.storage().write( 1, other.terms().bv_val( 0, 8 ) ) );

        if ( bits == 32 )
        {
            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.storage().write( u64( 1 ) << 32, u8( 0 ) ) );
        }

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.storage().copy( f.memory.layout().max(), 0, 2 ) );
        SYMSALA_CHECK( f.storage().is_pages() );
        f.check_byte( {
            .actual = f.storage().read( 1 ),
            .expected = f.byte( 5 ),
        } );
    } );
}

SYMSALA_TEST( concrete_array_operations )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        const auto source = f.allocate( 8 );
        const auto uninitialized = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        f.store( source, f.ctx.bv_val( 0x8877665544332211ull, 64 ) );
        f.promote();

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( source, 8 ),
            .expected = f.ctx.bv_val( 0x8877665544332211ull, 64 ),
        } );

        const auto uninitialized_step = f.memory.load(
            f.memory.fork( f.state ), uninitialized, f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        const auto destination = f.allocate( 8 );
        f.copy( destination, source, 8 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( destination, 8 ),
            .expected = f.load( source, 8 ),
        } );

        f.copy( destination, uninitialized, 4 );
        const auto uninitialized_step_2 = f.memory.load(
            f.memory.fork( f.state ), destination, f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step_2,
            .expected = mem::FaultKind::Uninitialized,
        } );

        f.fill( destination, f.ctx.bv_val( 0xab, 8 ), 4 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( destination, 4 ),
            .expected = f.ctx.bv_val( 0xabababab, 32 ),
        } );

        f.symbolize( destination, 2 );
        const auto symbolic = f.load( destination, 2 );

        SYMSALA_CHECK( !symbolic.is_numeral() );

        f.copy( f.offset( destination, 2 ), destination, 2 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( f.offset( destination, 2 ), 2 ),
            .expected = symbolic,
        } );

        const auto resized = f.reallocate( destination, 12 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( resized, 2 ),
            .expected = symbolic,
        } );

        const auto uninitialized_step_3 = f.memory.load(
            f.memory.fork( f.state ), f.offset( resized, 8 ), f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step_3,
            .expected = mem::FaultKind::Uninitialized,
        } );

        const auto use_after_lifetime_step = f.memory.load(
            f.memory.fork( f.state ), destination, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        f.deallocate( resized );

        const auto use_after_lifetime_step_2 = f.memory.load(
            f.memory.fork( f.state ), resized, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step_2,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( array_allocation_and_low_bits )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        f.promote();
        const auto symbolic = f.allocate( 2, mem::StorageDuration::Heap,
            mem::InitialContents::Symbolic );
        const auto first = f.load( symbolic, 1 );
        const auto second = f.load( f.offset( symbolic, 1 ), 1 );

        auto solver = f.solvers.create();
        solver.add( first != second );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );

        auto store = f.store_spec( 1 );
        store.access.value_bits = 1;
        store.access.sub_byte = mem::SubBytePolicy::LowBit;
        f.accept( f.state, f.memory.store( f.memory.fork( f.state ),
            symbolic, f.ctx.bv_val( 1, 1 ), store ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( symbolic, 1 ),
            .expected = f.ctx.bv_val( 1, 8 ),
        } );

        auto load = f.load_spec( 1 );
        load.access.value_bits = 1;
        load.access.sub_byte = mem::SubBytePolicy::LowBit;

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.accept( f.state, f.memory.load(
                f.memory.fork( f.state ), symbolic, load ) ),
            .expected = f.ctx.bv_val( 1, 1 ),
        } );
    } );
}

SYMSALA_TEST( conditional_array_stores )
{
    for_pointer_widths( [ & ]( u32 bits )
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

        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 2u,
        } );

        const auto address_u64 = *address.numeral_u64();
        f.check_byte( {
            .actual = f.storage( step[ 0 ].state() ).read( address_u64 ),
            .expected = f.byte( 9 ),
        } );
        f.check_byte( {
            .actual = f.storage( step[ 1 ].state() ).read( address_u64 ),
            .expected = f.byte( 0 ),
        } );
        f.check_byte( {
            .actual = f.storage( sibling ).read( address_u64 ),
            .expected = f.byte( 0 ),
        } );
    } );
}

SYMSALA_TEST( guarded_initializedness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        const auto address = f.allocate( 2 );
        const auto initialized = f.ctx.fresh( "initialized", f.ctx.bool_sort() );
        f.storage().write( address, { f.ctx.bv_val( 0x34, 8 ), initialized } );
        f.store( f.offset( address, 1 ), f.ctx.bv_val( 0x12, 8 ) );

        auto step = f.memory.load(
            f.memory.fork( f.state ), address, f.load_spec( 2 ) );

        f.check_conditional_load( step, !initialized,
            f.ctx.bv_val( 0x1234, 16 ) );

        auto spec = f.load_spec( 2 );
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        spec.enable = enable;
        spec.fallback = f.ctx.bv_val( 0x9876, 16 );
        auto conditional = f.memory.load(
            f.memory.fork( f.state ), address, spec );

        f.check_conditional_load( conditional,
            enable && !initialized,
            ite( enable, f.ctx.bv_val( 0x1234, 16 ), *spec.fallback ) );

        spec.enable = f.ctx.bool_val( false );
        auto disabled = f.memory.load( f.memory.fork( f.state ), address, spec );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.accept( f.state, std::move( disabled ) ),
            .expected = *spec.fallback,
        } );

        const auto second_initialized = f.ctx.fresh(
            "second_initialized", f.ctx.bool_sort() );
        f.storage().write( f.offset( address, 1 ),
            { f.ctx.bv_val( 0x12, 8 ), second_initialized } );
        const auto both = initialized && second_initialized;
        auto combined = f.memory.load(
            f.memory.fork( f.state ), address, f.load_spec( 2 ) );

        f.check_conditional_load( combined, !both,
            f.ctx.bv_val( 0x1234, 16 ) );

        f.storage().write( f.offset( address, 1 ), f.byte( 0, false ) );
        const auto uninitialized_step = f.memory.load(
            f.memory.fork( f.state ), address, f.load_spec( 2 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );
    } );
}

SYMSALA_TEST( allocator_validation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ArrayStorageFixture f( bits );

        const auto stack = f.allocate_stack( 1, 7 );
        f.promote();
        f.retire_scope( 7 );

        const auto use_after_lifetime_step = f.memory.load(
            f.memory.fork( f.state ), stack, f.load_spec( 1 ) );

        f.check_fault( {
            .step = use_after_lifetime_step,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );

        const auto invalid_access_step = f.memory.load(
            f.memory.fork( f.state ), f.pointer( 0 ), f.load_spec( 1 ) );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );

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
            {
                SYMSALA_CHECK_EXPR( f.solvers, {
                    .actual = guarded[ i ].guard,
                    .expected = f.ctx.FALSE,
                } );
            }
        }

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = retired,
            .expected = pointer == stack,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = invalid,
            .expected = pointer != stack,
        } );

        mem::AllocRequest request{ .size = f.pointer( 2 ),
            .contents = mem::InitialContents::Zero,
            .permissions = { .read = false, .write = true } };
        const auto protected_address = f.accept( f.state,
            f.memory.allocate( f.memory.fork( f.state ), request ) ).base;

        const auto permission_denied_step = f.memory.load(
            f.memory.fork( f.state ), protected_address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = permission_denied_step,
            .expected = mem::FaultKind::PermissionDenied,
        } );

        const auto out_of_bounds_step = f.memory.load(
            f.memory.fork( f.state ), protected_address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

} // namespace sala::sym::test
