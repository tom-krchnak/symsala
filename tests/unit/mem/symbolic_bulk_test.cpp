#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/symbolic_bulk.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( fill_whole_ranges )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto base = f.allocate( 4 );
        const auto address = f.address();
        const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 128 ) );
        const auto value = f.ctx.fresh( "fill_byte", f.ctx.bv_sort( 8 ) );
        const auto before = f.memory.fork( f.state );

        auto step = f.memory.fill( f.memory.fork( f.state ), address, value, length );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = length == f.ctx.bv_zero( 128 )
                || f.nonempty_fits( address, length, base, 4 ),
        } );

        f.check_successes( step, [ & ]( const mem::State &state )
        {
            SYMSALA_CHECK( f.allocator( state ).is_concrete() );

            for ( u64 i = 0; i < 4; ++i )
            {
                const auto at = f.offset( base, i );
                const auto inside = uge( at, address )
                    && ult( zext( at, 129 - bits ) - zext( address, 129 - bits ),
                        zext( length, 1 ) );
                const auto actual = f.byte_at( state, at );

                f.check_byte( {
                    .actual = actual,
                    .expected = {
                        .value = ite( inside, value, f.ctx.bv_zero( 8 ) ),
                        .initialized = f.ctx.TRUE,
                    },
                } );
            }
        } );

        SYMSALA_CHECK( f.storage( before ).is_pages() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( base, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( copy_snapshots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto base = f.allocate( 6, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );

        f.store( base, f.ctx.bv_val( 10, 8 ) );
        f.store( f.offset( base, 2 ), f.ctx.bv_val( 30, 8 ) );

        const auto source = f.address();
        const auto destination = f.address();
        const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 8 ) );
        const auto empty = length == f.ctx.bv_zero( 8 );
        const auto valid = f.nonempty_fits( source, length, base, 6 )
            && f.nonempty_fits( destination, length, base, 6 );

        auto step = f.memory.copy( f.memory.fork( f.state ), destination, source,
            length, mem::OverlapPolicy::Allow );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = empty || valid,
        } );
        f.check_successes( step, [ & ]( const mem::State &state )
        {
            for ( u64 i = 0; i < 6; ++i )
            {
                const auto at = f.offset( base, i );
                const auto inside = uge( at, destination )
                    && ult( zext( at, 1 ) - zext( destination, 1 ),
                        zext( length, bits + 1 - 8 ) );
                const auto old = f.byte_at( f.state, at );
                const auto copied = f.byte_at( f.state, source + ( at - destination ) );
                const auto actual = f.byte_at( state, at );

                f.check_byte( {
                    .actual = actual,
                    .expected = {
                        .value = ite( inside, copied.value, old.value ),
                        .initialized = ite( inside, copied.initialized, old.initialized ),
                    },
                } );
            }
        } );

        auto no_overlap = f.memory.copy( f.memory.fork( f.state ), destination, source,
            length, mem::OverlapPolicy::Disallow );
        const auto distance = ite( uge( destination, source ),
            destination - source, source - destination );
        const auto intersects = ult( distance, zext( length, bits - 8 ) );

        f.check_partition( no_overlap );
        f.check_equivalent( {
            .actual = f.fault_guard( no_overlap, mem::FaultKind::OverlappingCopy ),
            .expected = !empty && valid && intersects,
        } );
        f.check_equivalent( {
            .actual = f.success_guard( no_overlap ),
            .expected = empty || ( valid && !intersects ),
        } );
    } );
}

SYMSALA_TEST( fixed_bulk_ranges_keep_pages_after_symbolic_allocation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );
        const auto src = f.allocate( 4 );
        const auto dst = f.allocate( 4 );
        (void) f.allocate_symbolic( f.extent() );
        const auto sibling = f.memory.fork( f.state );

        f.fill( src, f.ctx.bv_val( 0x5a, 8 ), 4 );
        f.copy( dst, src, 4, mem::OverlapPolicy::Allow );
        SYMSALA_CHECK( f.storage().is_pages() );
        const auto actual = f.install( f.memory.load( f.memory.fork( f.state ),
            dst, f.load_spec( 4 ) ) );
        const auto original = f.install( f.memory.load( f.memory.fork( sibling ),
            dst, f.load_spec( 4 ) ) );
        f.check_equivalent( {
            .actual = actual,
            .expected = f.ctx.bv_val( 0x5a5a5a5a, 32 )
        } );
        f.check_equivalent( {
            .actual = original,
            .expected = f.ctx.bv_zero( 32 )
        } );
    } );
}

SYMSALA_TEST( fresh_symbolic_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto base = f.allocate( 4 );
        const auto address = f.address();
        const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 8 ) );
        auto first = f.memory.symbolize( f.memory.fork( f.state ), address, length );

        auto second = f.memory.symbolize( f.memory.fork( f.state ), address, length );

        f.check_equivalent( {
            .actual = f.success_guard( first ),
            .expected = length == f.ctx.bv_zero( 8 )
                || f.nonempty_fits( address, length, base, 4 ),
        } );
        f.check_successes( first, [ & ]( const mem::State &state )
        {
            for ( u64 i = 0; i < 4; ++i )
            {
                const auto at = f.offset( base, i );
                const auto changed = uge( at, address )
                    && ult( zext( at, 1 ) - zext( address, 1 ),
                        zext( length, bits + 1 - 8 ) );
                const auto actual = f.byte_at( state, at );

                f.check_equivalent( {
                    .actual = actual.initialized,
                    .expected = f.ctx.TRUE,
                } );
                f.check_equivalent( {
                    .actual = !changed && actual.value != f.ctx.bv_zero( 8 ),
                    .expected = f.ctx.FALSE,
                } );
            }
        } );

        f.path.push_back( address == base );
        f.path.push_back( length == f.ctx.bv_val( 2, 8 ) );

        for ( u64 i = 0; i < first.size(); ++i )
        {
            if ( !first[ i ].is_success() )
                continue;

            const auto a = f.byte_at( first[ i ].state(), base ).value;
            const auto b = f.byte_at( first[ i ].state(), f.offset( base, 1 ) ).value;

            f.check_possible( first[ i ].guard && a == f.ctx.bv_val( 17, 8 )
                && b == f.ctx.bv_val( 42, 8 ) );

            for ( u64 j = 0; j < second.size(); ++j )
            {
                if ( second[ j ].is_success() )
                {
                    const auto c = f.byte_at( second[ j ].state(), base ).value;

                    f.check_possible( first[ i ].guard && second[ j ].guard && a != c );
                    break;
                }
            }

            break;
        }
    } );
}

SYMSALA_TEST( allocation_metadata_faults )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto size = f.extent();
        const auto base = f.allocate_symbolic( size );
        const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 128 ) );

        auto step = f.memory.fill( f.memory.fork( f.state ), base,
            f.ctx.bv_val( 7, 8 ), length );
        const auto fits = ule( length, zext( size, 128 - bits ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = fits,
        } );
        f.check_successes( step, [ & ]( const mem::State &state )
        {
            const auto byte = f.byte_at( state, base );
            const auto changed = length != f.ctx.bv_zero( 128 );

            f.check_equivalent( {
                .actual = byte.initialized,
                .expected = changed,
            } );
            f.check_equivalent( {
                .actual = byte.value,
                .expected = ite( changed, f.ctx.bv_val( 7, 8 ), f.ctx.bv_zero( 8 ) ),
            } );
        } );

        f.install( f.memory.deallocate( f.memory.fork( f.state ), base ) );

        auto dead = f.memory.symbolize( f.memory.fork( f.state ), base, length );

        f.check_partition( dead );
        f.check_equivalent( {
            .actual = f.success_guard( dead ),
            .expected = length == f.ctx.bv_zero( 128 ),
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( dead, mem::FaultKind::UseAfterLifetime ),
            .expected = length != f.ctx.bv_zero( 128 ) && fits,
        } );
    } );
}

SYMSALA_TEST( copy_bases_and_liveness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto size = f.extent();
        const auto source = f.allocate_symbolic( size );
        const auto destination = f.allocate_symbolic( f.pointer( 2 ) );
        f.install( f.memory.fill( f.memory.fork( f.state ), source,
            f.ctx.bv_val( 42, 8 ), f.pointer( 1 ) ) );

        const auto release = f.ctx.fresh( "release", f.ctx.bool_sort() );
        f.install( f.memory.deallocate( f.memory.fork( f.state ),
            ite( release, source, f.pointer( 0 ) ) ) );

        auto step = f.memory.copy( f.memory.fork( f.state ), destination, source,
            f.pointer( 2 ), mem::OverlapPolicy::Allow );
        const auto fits = uge( size, f.pointer( 2 ) );

        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = fits && !release,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::UseAfterLifetime ),
            .expected = fits && release,
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( step, mem::FaultKind::OutOfBounds ),
            .expected = !fits,
        } );
        f.check_successes( step, [ & ]( const mem::State &state )
        {
            const auto first = f.byte_at( state, destination );
            const auto second = f.byte_at( state, f.offset( destination, 1 ) );

            f.check_byte( {
                .actual = first,
                .expected = {
                    .value = f.ctx.bv_val( 42, 8 ),
                    .initialized = f.ctx.TRUE,
                },
            } );
            f.check_equivalent( {
                .actual = second.initialized,
                .expected = f.ctx.FALSE,
            } );
        } );
        f.check_equivalent( {
            .actual = f.byte_at( f.state, destination ).initialized,
            .expected = f.ctx.FALSE,
        } );
    } );
}

SYMSALA_TEST( copy_permission_priority )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto readonly = f.allocate_with_permissions( 2, { true, false } );
        const auto writeonly = f.allocate_with_permissions( 2, { false, true } );
        const auto length = f.extent();

        auto bad_destination = f.memory.copy( f.memory.fork( f.state ), readonly,
            f.pointer( 0 ), length, mem::OverlapPolicy::Disallow );

        f.check_partition( bad_destination );
        f.check_equivalent( {
            .actual = f.fault_guard( bad_destination, mem::FaultKind::PermissionDenied ),
            .expected = length != f.pointer( 0 ) && ule( length, f.pointer( 2 ) ),
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( bad_destination, mem::FaultKind::InvalidAccess ),
            .expected = f.ctx.FALSE,
        } );

        auto bad_source = f.memory.copy( f.memory.fork( f.state ), writeonly,
            writeonly, length, mem::OverlapPolicy::Disallow );

        f.check_partition( bad_source );
        f.check_equivalent( {
            .actual = f.fault_guard( bad_source, mem::FaultKind::PermissionDenied ),
            .expected = length != f.pointer( 0 ) && ule( length, f.pointer( 2 ) ),
        } );
        f.check_equivalent( {
            .actual = f.fault_guard( bad_source, mem::FaultKind::OverlappingCopy ),
            .expected = f.ctx.FALSE,
        } );
    } );
}

SYMSALA_TEST( permissions_and_boundaries )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        SymbolicBulkFixture f( bits );

        const auto base = f.allocate_with_permissions( 4, { true, false } );
        const auto length = f.extent();

        auto readonly = f.memory.fill( f.memory.fork( f.state ), base,
            f.ctx.bv_zero( 8 ), length );

        f.check_partition( readonly );
        f.check_equivalent( {
            .actual = f.fault_guard( readonly, mem::FaultKind::PermissionDenied ),
            .expected = length != f.pointer( 0 ) && ule( length, f.pointer( 4 ) ),
        } );
        f.check_equivalent( {
            .actual = f.success_guard( readonly ),
            .expected = length == f.pointer( 0 ),
        } );

        const auto address = f.address();
        const std::array kind_cases = { 0, 1, 2 };

        for_subtests( combinations( kind_cases ),
            [ & ]( const auto kind )
        {
            auto zero = kind == 0
                ? f.memory.fill( f.memory.fork( f.state ),
                    address, f.ctx.bv_zero( 8 ), f.pointer( 0 ) )
                : kind == 1
                    ? f.memory.symbolize( f.memory.fork( f.state ), address, f.pointer( 0 ) )
                    : f.memory.copy( f.memory.fork( f.state ), address, f.pointer( 0 ),
                        f.pointer( 0 ), mem::OverlapPolicy::Disallow );

            SYMSALA_CHECK_EQUAL( {
                .actual = zero.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK( zero[ 0 ].is_success() && zero[ 0 ].guard.is_true() );
            SYMSALA_CHECK( f.storage( zero[ 0 ].state() ).is_pages() );
        } );
        f.allocate( f.memory.layout().max() - 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );

        auto wrap = f.memory.symbolize( f.memory.fork( f.state ), last, length );

        f.check_partition( wrap );
        f.check_equivalent( {
            .actual = f.success_guard( wrap ),
            .expected = ule( length, f.pointer( 1 ) ),
        } );
    } );
}

} // namespace sala::sym::test
