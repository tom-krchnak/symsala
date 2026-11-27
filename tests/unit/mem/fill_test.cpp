#include "framework.hpp"
#include "fixture/symbolic_pointer.hpp"
#include "eval/fixture/evaluator.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( fill )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "fill_preserves_surrounding_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            f.store( address, f.ctx.bv_val( 0xffffffffffffffffULL, 64 ) );

            f.fill( f.offset( address, 2 ), f.ctx.bv_val( 0xab, 8 ), 4 );

            SYMSALA_CHECK_EQUAL( f.load( address, 8 ).numeral_u64(),
                0xffffababababffffULL );
        } );

        subtest( prefix + "fill_initializes_only_the_requested_range", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );

            f.fill( f.offset( address, 2 ), f.ctx.bv_val( 0x7b, 8 ), 4 );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 2 ), 4 ).numeral_u64(),
                0x7b7b7b7bu );
            for ( const auto i : { 0u, 1u, 6u, 7u } )
            {
                f.fault( f.memory.load( std::move( f.state ),
                    f.offset( address, i ), f.load_spec( 1 ) ),
                    mem::FaultKind::Uninitialized );
            }
        } );

        subtest( prefix + "fill_crosses_page_boundaries", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 602 );

            f.fill( f.offset( address, 1 ), f.ctx.bv_val( 0xff, 8 ), 600 );

            for ( u64 i = 1; i <= 600; ++i )
                SYMSALA_CHECK_EQUAL( f.load( f.offset( address, i ), 1 ).numeral_u64(), 0xffu );

            SYMSALA_CHECK_EQUAL( f.load( address, 1 ).numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 601 ), 1 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_fill_repeats_the_same_byte", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto byte = f.ctx.fresh( "fill_byte", f.ctx.bv_sort( 8 ) );

            f.fill( address, byte, 4 );

            for ( u64 i = 0; i < 4; ++i )
                SYMSALA_CHECK_EXPR( f.solvers, f.load( f.offset( address, i ), 1 ), byte );

            const auto pair = sala::sym::concat( byte, byte );
            const auto expected = sala::sym::concat( pair, pair );

            SYMSALA_CHECK_EXPR( f.solvers, f.load( address, 4 ), expected );
        } );

        subtest( prefix + "fill_simplifies_the_byte_value", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            f.store( address, f.ctx.bv_val( 0xffffffff, 32 ) );
            const auto byte = f.ctx.bv_ones( 8 ) + f.ctx.bv_one( 8 );

            f.fill( address, byte, 4 );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "empty_fill_does_not_access_storage", [ = ]
        {
            MemoryFixture f( bits );
            const auto empty = f.allocate( 0 );
            const auto dead = f.allocate( 4 );
            f.deallocate( dead );
            const auto symbolic = f.ctx.fresh( "unused_fill", f.ctx.bv_sort( bits ) );
            const auto byte = f.ctx.bv_val( 0xab, 8 );

            f.fill( f.pointer( 0 ), byte, 0 );
            f.fill( empty, byte, 0 );
            f.fill( dead, byte, 0 );
            f.fill( symbolic, byte, 0 );
        } );

        subtest( prefix + "invalid_fill_ranges_are_atomic", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto next = f.allocate( 4 );
            const auto byte = f.ctx.bv_val( 0xff, 8 );
            f.store( address, f.ctx.bv_val( 17, 32 ) );

            f.fault( f.memory.fill( std::move( f.state ), f.offset( address, 3 ),
                byte, f.pointer( 2 ) ), mem::FaultKind::OutOfBounds );
            f.fault( f.memory.fill( std::move( f.state ), address,
                byte, f.pointer( f.memory.layout().max() ) ), mem::FaultKind::OutOfBounds );
            f.fault( f.memory.fill( std::move( f.state ), f.pointer( 0 ),
                byte, f.pointer( 1 ) ), mem::FaultKind::InvalidAccess );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 17u );
            SYMSALA_CHECK_EQUAL( f.load( next, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "fill_checks_lifetime_and_write_permission", [ = ]
        {
            MemoryFixture f( bits );
            const auto heap = f.allocate( 4 );
            const auto stack = f.allocate_stack( 4, 7 );
            f.deallocate( heap );
            f.retire_scope( 7 );
            const auto byte = f.ctx.bv_val( 1, 8 );

            for ( const auto &dead : { heap, stack } )
                f.fault( f.memory.fill( std::move( f.state ), dead,
                    byte, f.pointer( 4 ) ), mem::FaultKind::UseAfterLifetime );

            mem::AllocRequest request{ .size = f.pointer( 4 ),
                .contents = mem::InitialContents::Zero, .permissions = { .write = false } };
            const auto readonly = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            f.fault( f.memory.fill( std::move( f.state ), readonly,
                byte, f.pointer( 4 ) ), mem::FaultKind::PermissionDenied );

            SYMSALA_CHECK_EQUAL( f.load( readonly, 4 ).numeral_u64(), 0u );

            request.permissions = { .read = false };
            const auto writeonly = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            f.fill( writeonly, byte, 4 );
        } );

        subtest( prefix + "symbolic_fill_address_or_extent_has_guarded_success", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto symbolic = f.ctx.fresh( "fill_address", f.ctx.bv_sort( bits ) );
            const auto byte = f.ctx.bv_val( 1, 8 );

            auto write = f.memory.fill( f.memory.fork( f.state ), symbolic, byte, f.pointer( 1 ) );
            f.check_partition( write );
            f.equivalent( f.success_guard( write ), f.inside( symbolic, address, 4 ) );

            auto sized = f.memory.fill( f.memory.fork( f.state ), address, byte, symbolic );
            f.check_partition( sized );
            f.equivalent( f.success_guard( sized ), ule( symbolic, f.pointer( 4 ) ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "fill_extent_is_not_truncated", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto byte = f.ctx.bv_val( 0xab, 8 );
            MemoryFixture::accept( f.state, f.memory.fill( std::move( f.state ),
                address, byte, f.ctx.bv_val( 4, 128 ) ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0xababababu );

            const auto huge = shl( f.ctx.bv_one( 128 ), f.ctx.bv_val( 64, 128 ) );
            f.fault( f.memory.fill( std::move( f.state ), address, byte, huge ),
                mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "fill_rejects_malformed_inputs_even_for_zero_length", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto byte = f.ctx.bv_val( 1, 8 );
            const auto boolean = f.ctx.bool_val( false );

            f.incomplete( f.memory.fill( std::move( f.state ), address,
                f.ctx.bv_val( 0xab, 16 ), f.pointer( 0 ) ) );
            f.incomplete( f.memory.fill( std::move( f.state ), address,
                boolean, f.pointer( 0 ) ) );
            f.incomplete( f.memory.fill( std::move( f.state ),
                f.ctx.bv_val( 0, bits + 8 ), byte, f.pointer( 0 ) ) );
            f.incomplete( f.memory.fill( std::move( f.state ), boolean, byte, f.pointer( 0 ) ) );
            f.incomplete( f.memory.fill( std::move( f.state ), address, byte, boolean ) );

            SYMSALA_CHECK_THROWS_AS( f.memory.fill( std::move( f.state ),
                address, Expr{}, f.pointer( 0 ) ), exc::Error );

            smt::Context other( smt::ProviderKind::Z3 );
            const auto foreign = other.terms().bv_val( 1, 8 );

            SYMSALA_CHECK_THROWS_AS( f.memory.fill( std::move( f.state ),
                address, foreign, f.pointer( 0 ) ), exc::Error );
        } );

        subtest( prefix + "fill_at_last_address_does_not_wrap", [ = ]
        {
            MemoryFixture f( bits );
            f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto last = f.pointer( f.memory.layout().max() );
            const auto byte = f.ctx.bv_val( 0xab, 8 );

            f.fill( last, byte, 1 );
            f.fault( f.memory.fill( std::move( f.state ), last,
                f.ctx.bv_val( 0, 8 ), f.pointer( 2 ) ), mem::FaultKind::OutOfBounds );

            SYMSALA_CHECK_EQUAL( f.load( last, 1 ).numeral_u64(), 0xabu );
        } );

        subtest( prefix + "fill_is_path_local", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4, mem::StorageDuration::Heap, mem::InitialContents::Symbolic );
            const auto original = f.load( address, 4 );
            auto child = f.memory.fork( f.state );

            MemoryFixture::accept( child, f.memory.fill( std::move( child ), address,
                f.ctx.bv_val( 7, 8 ), f.pointer( 4 ) ) );
            const auto filled = MemoryFixture::accept( child,
                f.memory.load( std::move( child ), address, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( filled.numeral_u64(), 0x07070707u );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( address, 4 ), original );
        } );

        subtest( prefix + "MEMSET_applies_immediately_and_rejects_bad_ranges", [ = ]
        {
            EvaluatorFixture f( { bits / 8, 1, 1 }, {}, bits );
            const auto address = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.set_local( 0, address );
            f.set_local( 1, 0x55 );
            f.set_local( 2, 4 );
            f.add( Opcode::MEMSET, { { 0, Descriptor::LOCAL },
                { 1, Descriptor::LOCAL }, { 2, Descriptor::LOCAL } } );

            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, address, 4 ).numeral_u64(),
                0x55555555u );

            f.set_local( 1, 0xff );
            f.set_local( 2, 5 );

            SYMSALA_CHECK_THROWS_AS( f.evaluator->step( *f.state ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, address, 4 ).numeral_u64(),
                0x55555555u );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );
    }
}

} // namespace sala::sym::test
