#include "fixture/symbolic_pointer.hpp"
#include "mem/ops/page_window.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( window_reads_current_values_and_initializedness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );
        const auto base = f.allocate( 33 );
        const auto first = *base.numeral_u64();
        const auto index = f.address() & f.pointer( 31 );
        const auto pointer = base + index;
        const auto input = f.ctx.fresh( "input",
            f.ctx.array_sort( f.ctx.bv_sort( bits ), f.ctx.bv_sort( 8 ) ) );
        for ( u64 i = 0; i < 33; ++i )
            f.storage().write( first + i, select( input, f.pointer( 17 + i ) ) );

        const auto read = f.load( pointer, 1 );
        const auto original = select( input, f.offset( index, 17 ) );
        f.check_equivalent( {
            .actual = read,
            .expected = original
        } );
        SYMSALA_CHECK( read.op() == Expr::Op::Select );
        f.check_equivalent( {
            .actual = f.load( pointer, 2 ),
            .expected = concat( select( input, f.offset( index, 18 ) ), original )
        } );
        SYMSALA_CHECK( f.storage().is_pages() );

        f.storage().write( first + 5, u8( 77 ) );
        f.storage().write( first + 9, mem::Byte{} );

        auto step = f.memory.load( f.memory.fork( f.state ),
            pointer, f.load_spec( 1 ) );
        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::Uninitialized ),
            .expected = index == f.pointer( 9 )
        } );

        const auto value = f.install( std::move( step ) );
        f.check_equivalent( {
            .actual = value,
            .expected = ite( index == f.pointer( 5 ),
                f.ctx.bv_val( 77, 8 ), original )
        } );
        SYMSALA_CHECK( f.storage().is_pages() );
    } );
}

SYMSALA_TEST( window_word_store_matches_flat_at_every_address )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );
        const auto base = f.allocate( 300, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto start = f.offset( base, 247 );
        f.fill( start, f.ctx.bv_val( 42, 8 ), 20 );
        const auto pointer = start + ( f.address() & f.pointer( 15 ) );
        const auto word = f.ctx.fresh( "word", f.ctx.bv_sort( 32 ) );
        const auto probe = f.symbolic_pointer( "probe" );
        auto spec = f.store_spec( 4 );
        spec.enable = f.ctx.fresh( "enabled", f.ctx.bool_sort() );

        auto flat = f.memory.fork( f.state );
        f.storage( flat ).promote();
        auto expected = f.memory.store( std::move( flat ), pointer, word, spec );
        auto actual = f.memory.store( f.memory.fork( f.state ), pointer, word, spec );
        SYMSALA_CHECK( actual.size() == 2 );
        SYMSALA_CHECK( expected.size() == 2 );
        f.check_partition( actual );

        for ( u64 i = 0; i < 2; ++i )
        {
            auto copy = f.memory.fork( f.success( actual, i ).state() );
            SYMSALA_CHECK( f.storage( copy ).is_pages() );
            f.check_equivalent( {
                .actual = actual[ i ].guard,
                .expected = expected[ i ].guard
            } );
            f.check_byte( {
                .actual = f.storage( copy ).read( probe ),
                .expected = f.storage( f.success( expected, i ).state() ).read( probe )
            } );
        }

        SYMSALA_CHECK( f.load( start, 4 ).numeral_u64() == 0x2a2a2a2a );
        SYMSALA_CHECK( f.peek( f.success( actual, 1 ).state(), start, 4 )
            .numeral_u64() == 0x2a2a2a2a );
    } );
}

SYMSALA_TEST( window_limit_counts_bytes_not_pointer_width_or_models )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );
        const auto base = f.allocate( 64 );
        const auto pointer = base + ( f.address() & f.pointer( 31 ) );
        const auto far = ite( f.ctx.fresh( "choose", f.ctx.bool_sort() ),
            base, f.offset( base, 32 ) );
        const auto byte = f.ctx.bv_val( 71, 8 );
        f.store( pointer, byte );
        SYMSALA_CHECK( f.storage().is_pages() );
        f.load( pointer, 2 );
        SYMSALA_CHECK( f.storage().is_pages() );

        auto wide = f.memory.store( f.memory.fork( f.state ), pointer,
            f.ctx.bv_zero( 16 ), f.store_spec( 2 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( f.success( wide ).state() ).kind(),
            .expected = mem::ByteStorageKind::Objects
        } );

        auto load = f.memory.load( f.memory.fork( f.state ),
            far, f.load_spec( 1 ) );
        auto store = f.memory.store( f.memory.fork( f.state ),
            far, byte, f.store_spec( 1 ) );
        f.check_equivalent( {
            .actual = f.success_guard( load ),
            .expected = f.ctx.TRUE
        } );
        f.check_equivalent( {
            .actual = f.success_guard( store ),
            .expected = f.ctx.TRUE
        } );
        f.install( std::move( load ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage().kind(),
            .expected = mem::ByteStorageKind::Objects
        } );
        f.install( std::move( store ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage().kind(),
            .expected = mem::ByteStorageKind::Objects
        } );

        using mem::ops::PageWindow;
        const auto max = f.memory.layout().max();
        const auto last_two = ite( f.ctx.fresh( "side", f.ctx.bool_sort() ),
            f.pointer( max - 1 ), f.pointer( max ) );
        SYMSALA_CHECK( PageWindow::find( last_two, 1 ).has_value() );
        SYMSALA_CHECK( !PageWindow::find( last_two, 2 ) );
        SYMSALA_CHECK( !PageWindow::find( f.offset( last_two, 1 ), 1 ) );
        SYMSALA_CHECK( !PageWindow::find( f.address(), 1 ) );
    } );
}

SYMSALA_TEST( window_store_with_an_empty_lane_falls_back )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );
        const auto base = f.allocate( 4 );
        const auto last = f.offset( base, 3 ).simplify();

        f.storage().write( *last.numeral_u64(), mem::Byte{} );
        const auto index = f.address() & f.pointer( 3 );
        f.store( base + index, f.ctx.bv_val( 77, 8 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage().kind(),
            .expected = mem::ByteStorageKind::Objects
        } );

        auto read = f.memory.load( f.memory.fork( f.state ),
            last, f.load_spec( 1 ) );
        f.check_partition( read );
        f.check_equivalent( {
            .actual = f.fault_guard( read, mem::FaultKind::Uninitialized ),
            .expected = index != f.pointer( 3 )
        } );
        f.check_equivalent( {
            .actual = f.install( std::move( read ) ),
            .expected = f.ctx.bv_val( 77, 8 )
        } );
    } );
}

SYMSALA_TEST( window_does_not_authorize_faulting_accesses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );
        const auto base = f.allocate( 4 );
        const auto readonly = f.allocate_with_permissions( 4,
            { .read = true, .write = false } );
        const auto ok = f.ctx.fresh( "ok", f.ctx.bool_sort() );
        const auto cross = f.ctx.fresh( "cross", f.ctx.bool_sort() );
        const auto pointer = ite( ok, f.offset( base, 2 ),
            ite( cross, f.offset( base, 3 ), readonly ) );
        const auto write = f.memory.store( f.memory.fork( f.state ), pointer,
            f.ctx.bv_zero( 16 ), f.store_spec( 2 ) );

        f.check_partition( write );
        f.check_equivalent( {
            .actual = f.success_guard( write ),
            .expected = ok
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( write, mem::FaultKind::OutOfBounds ),
            .expected = !ok && cross
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( write, mem::FaultKind::PermissionDenied ),
            .expected = !ok && !cross
        } );

        const auto interior = base + ( f.address() & f.pointer( 1 ) );
        auto spec = f.load_spec( 2 );
        spec.access.alignment = 2;
        const auto aligned = f.memory.load( f.memory.fork( f.state ),
            interior, spec );
        f.check_equivalent( {
            .actual = f.fault_guard( aligned, mem::FaultKind::Misaligned ),
            .expected = ( interior & f.pointer( 1 ) ) != f.pointer( 0 )
        } );

        f.deallocate( base );
        const auto dead = f.memory.load( f.memory.fork( f.state ),
            interior, f.load_spec( 1 ) );
        f.check_equivalent( {
            .actual = f.fault_guard( dead, mem::FaultKind::UseAfterLifetime ),
            .expected = f.ctx.TRUE
        } );
    } );
}

SYMSALA_TEST( window_with_symbolic_allocation_lifetime )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );
        const auto a = f.allocate( 2 );
        const auto b = f.allocate( 2 );
        const auto free_a = f.ctx.fresh( "free_a", f.ctx.bool_sort() );
        f.install( f.memory.deallocate(
            f.memory.fork( f.state ), ite( free_a, a, b ) ) );
        SYMSALA_CHECK( f.allocator().is_symbolic() );

        const auto pointer = a + ( f.address() & f.pointer( 1 ) );
        const auto step = f.memory.store( f.memory.fork( f.state ), pointer,
            f.ctx.bv_val( 7, 8 ), f.store_spec( 1 ) );
        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = !free_a
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::UseAfterLifetime ),
            .expected = free_a
        } );
    } );
}

} // namespace sala::sym::test
