#include "framework.hpp"
#include "fixture/symbolic_bulk.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( symbolic_bulk )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + "_";

        subtest( prefix + "fill_validates_whole_ranges_and_preserves_other_bytes", [ = ]
        {
            SymbolicBulkFixture f( bits );
            const auto base = f.allocate( 4 );
            const auto address = f.address();
            const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 128 ) );
            const auto value = f.ctx.fresh( "fill_byte", f.ctx.bv_sort( 8 ) );
            const auto before = f.memory.fork( f.state );

            auto step = f.memory.fill( f.memory.fork( f.state ), address, value, length );
            f.equivalent( f.success_guard( step ), length == f.ctx.bv_zero( 128 )
                || f.nonempty_fits( address, length, base, 4 ) );

            f.successes( step, [ & ]( const mem::State &state )
            {
                SYMSALA_CHECK( mem::memory_data( state ).allocator.is_concrete() );

                for ( u64 i = 0; i < 4; ++i )
                {
                    const auto at = f.offset( base, i );
                    const auto inside = uge( at, address )
                        && ult( zext( at, 129 - bits ) - zext( address, 129 - bits ),
                            zext( length, 1 ) );
                    const auto actual = f.byte_at( state, at );

                    f.equivalent( actual.value, ite( inside, value, f.ctx.bv_zero( 8 ) ) );
                    f.equivalent( actual.initialized, f.ctx.TRUE );
                }
            } );

            SYMSALA_CHECK( mem::memory_data( before ).storage.is_pages() );
            SYMSALA_CHECK_EQUAL( f.load( base, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "copy_symbolic_ranges_preserve_snapshot_and_initializedness", [ = ]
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
            f.equivalent( f.success_guard( step ), empty || valid );
            f.successes( step, [ & ]( const mem::State &state )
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

                    f.equivalent( actual.value, ite( inside, copied.value, old.value ) );
                    f.equivalent( actual.initialized,
                        ite( inside, copied.initialized, old.initialized ) );
                }
            } );

            auto no_overlap = f.memory.copy( f.memory.fork( f.state ), destination, source,
                length, mem::OverlapPolicy::Disallow );
            const auto distance = ite( uge( destination, source ),
                destination - source, source - destination );
            const auto intersects = ult( distance, zext( length, bits - 8 ) );

            f.check_partition( no_overlap );
            f.equivalent( f.fault_guard( no_overlap, mem::FaultKind::OverlappingCopy ),
                !empty && valid && intersects );
            f.equivalent( f.success_guard( no_overlap ), empty || ( valid && !intersects ) );
        } );

        subtest( prefix + "symbolize_uses_independent_bytes_and_fresh_invocations", [ = ]
        {
            SymbolicBulkFixture f( bits );
            const auto base = f.allocate( 4 );
            const auto address = f.address();
            const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 8 ) );
            auto first = f.memory.symbolize( f.memory.fork( f.state ), address, length );
            auto second = f.memory.symbolize( f.memory.fork( f.state ), address, length );

            f.equivalent( f.success_guard( first ), length == f.ctx.bv_zero( 8 )
                || f.nonempty_fits( address, length, base, 4 ) );
            f.successes( first, [ & ]( const mem::State &state )
            {
                for ( u64 i = 0; i < 4; ++i )
                {
                    const auto at = f.offset( base, i );
                    const auto changed = uge( at, address )
                        && ult( zext( at, 1 ) - zext( address, 1 ),
                            zext( length, bits + 1 - 8 ) );
                    const auto actual = f.byte_at( state, at );
                    f.equivalent( actual.initialized, f.ctx.TRUE );
                    f.equivalent( !changed && actual.value != f.ctx.bv_zero( 8 ), f.ctx.FALSE );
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
                f.possible( first[ i ].guard && a == f.ctx.bv_val( 17, 8 )
                    && b == f.ctx.bv_val( 42, 8 ) );

                for ( u64 j = 0; j < second.size(); ++j )
                {
                    if ( second[ j ].is_success() )
                    {
                        const auto c = f.byte_at( second[ j ].state(), base ).value;
                        f.possible( first[ i ].guard && second[ j ].guard && a != c );
                        break;
                    }
                }

                break;
            }
        } );

        subtest( prefix + "symbolic_allocation_metadata_and_bulk_faults", [ = ]
        {
            SymbolicBulkFixture f( bits );
            const auto size = f.extent();
            const auto base = f.allocate_symbolic( size );
            const auto length = f.ctx.fresh( "length", f.ctx.bv_sort( 128 ) );

            auto step = f.memory.fill( f.memory.fork( f.state ), base,
                f.ctx.bv_val( 7, 8 ), length );
            const auto fits = ule( length, zext( size, 128 - bits ) );
            f.equivalent( f.success_guard( step ), fits );
            f.successes( step, [ & ]( const mem::State &state )
            {
                const auto byte = f.byte_at( state, base );
                const auto changed = length != f.ctx.bv_zero( 128 );
                f.equivalent( byte.initialized, changed );
                f.equivalent( byte.value, ite( changed, f.ctx.bv_val( 7, 8 ), f.ctx.bv_zero( 8 ) ) );
            } );

            f.install( f.memory.deallocate( f.memory.fork( f.state ), base ) );
            auto dead = f.memory.symbolize( f.memory.fork( f.state ), base, length );
            f.check_partition( dead );
            f.equivalent( f.success_guard( dead ), length == f.ctx.bv_zero( 128 ) );
            f.equivalent( f.fault_guard( dead, mem::FaultKind::UseAfterLifetime ),
                length != f.ctx.bv_zero( 128 ) && fits );
        } );

        subtest( prefix + "copy_symbolic_bases_and_conditional_liveness", [ = ]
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
            f.equivalent( f.success_guard( step ), fits && !release );
            f.equivalent( f.fault_guard( step, mem::FaultKind::UseAfterLifetime ), fits && release );
            f.equivalent( f.fault_guard( step, mem::FaultKind::OutOfBounds ), !fits );
            f.successes( step, [ & ]( const mem::State &state )
            {
                const auto first = f.byte_at( state, destination );
                const auto second = f.byte_at( state, f.offset( destination, 1 ) );
                f.equivalent( first.value, f.ctx.bv_val( 42, 8 ) );
                f.equivalent( first.initialized, f.ctx.TRUE );
                f.equivalent( second.initialized, f.ctx.FALSE );
            } );
            f.equivalent( f.byte_at( f.state, destination ).initialized, f.ctx.FALSE );
        } );

        subtest( prefix + "copy_permission_faults_follow_destination_then_source", [ = ]
        {
            SymbolicBulkFixture f( bits );
            const auto readonly = f.protected_object( 2, { true, false } );
            const auto writeonly = f.protected_object( 2, { false, true } );
            const auto length = f.extent();
            auto bad_destination = f.memory.copy( f.memory.fork( f.state ), readonly,
                f.pointer( 0 ), length, mem::OverlapPolicy::Disallow );
            f.check_partition( bad_destination );
            f.equivalent( f.fault_guard( bad_destination, mem::FaultKind::PermissionDenied ),
                length != f.pointer( 0 ) && ule( length, f.pointer( 2 ) ) );
            f.equivalent( f.fault_guard( bad_destination, mem::FaultKind::InvalidAccess ), f.ctx.FALSE );
            auto bad_source = f.memory.copy( f.memory.fork( f.state ), writeonly,
                writeonly, length, mem::OverlapPolicy::Disallow );
            f.check_partition( bad_source );
            f.equivalent( f.fault_guard( bad_source, mem::FaultKind::PermissionDenied ),
                length != f.pointer( 0 ) && ule( length, f.pointer( 2 ) ) );
            f.equivalent( f.fault_guard( bad_source, mem::FaultKind::OverlappingCopy ), f.ctx.FALSE );
        } );

        subtest( prefix + "permissions_wraparound_and_zero_length", [ = ]
        {
            SymbolicBulkFixture f( bits );
            const auto base = f.protected_object( 4, { true, false } );
            const auto length = f.extent();
            auto readonly = f.memory.fill( f.memory.fork( f.state ), base,
                f.ctx.bv_zero( 8 ), length );
            f.check_partition( readonly );
            f.equivalent( f.fault_guard( readonly, mem::FaultKind::PermissionDenied ),
                length != f.pointer( 0 ) && ule( length, f.pointer( 4 ) ) );
            f.equivalent( f.success_guard( readonly ), length == f.pointer( 0 ) );

            const auto address = f.address();
            for ( const auto kind : { 0, 1, 2 } )
            {
                auto zero = kind == 0
                    ? f.memory.fill( f.memory.fork( f.state ), address, f.ctx.bv_zero( 8 ), f.pointer( 0 ) )
                    : kind == 1
                        ? f.memory.symbolize( f.memory.fork( f.state ), address, f.pointer( 0 ) )
                        : f.memory.copy( f.memory.fork( f.state ), address, f.pointer( 0 ),
                            f.pointer( 0 ), mem::OverlapPolicy::Disallow );

                SYMSALA_CHECK_EQUAL( zero.size(), 1u );
                SYMSALA_CHECK( zero[ 0 ].is_success() && zero[ 0 ].guard.is_true() );
                SYMSALA_CHECK( mem::memory_data( zero[ 0 ].state() ).storage.is_pages() );
            }
            f.allocate( f.memory.layout().max() - 4, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto last = f.pointer( f.memory.layout().max() );
            auto wrap = f.memory.symbolize( f.memory.fork( f.state ), last, length );
            f.check_partition( wrap );
            f.equivalent( f.success_guard( wrap ), ule( length, f.pointer( 1 ) ) );
        } );
    }
}

} // namespace sala::sym::test
