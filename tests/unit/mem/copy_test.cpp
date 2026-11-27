#include "framework.hpp"
#include "fixture/symbolic_pointer.hpp"
#include "eval/fixture/evaluator.hpp"


namespace sala::sym::test
{

void seed_bytes( MemoryFixture &f, const Expr &address, u64 count )
{
    for ( u64 i = 0; i < count; ++i )
        f.store( f.offset( address, i ), f.ctx.bv_val( i % 251, 8 ) );
}

SYMSALA_TEST( copy )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "copy_preserves_source_and_surrounding_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 8 );
            const auto dst = f.allocate( 8 );
            f.store( src, f.ctx.bv_val( 0x8877665544332211ULL, 64 ) );
            f.store( dst, f.ctx.bv_val( 0xeeeeeeeeeeeeeeeeULL, 64 ) );

            f.copy( f.offset( dst, 2 ), f.offset( src, 1 ), 4 );

            SYMSALA_CHECK_EQUAL( f.load( src, 8 ).numeral_u64(), 0x8877665544332211ULL );
            SYMSALA_CHECK_EQUAL( f.load( dst, 8 ).numeral_u64(), 0xeeee55443322eeeeULL );
        } );

        for ( const auto backward : { false, true } )
        {
            const char *memmove_case = backward
                ? "memmove_backward_snapshot"
                : "memmove_forward_snapshot";

            subtest( prefix + memmove_case, [ = ]
            {
                MemoryFixture f( bits );
                const auto address = f.allocate( 16 );
                seed_bytes( f, address, 16 );
                const u64 dst = backward ? 2 : 0;
                const u64 src = backward ? 0 : 2;

                f.copy( f.offset( address, dst ), f.offset( address, src ),
                    8, mem::OverlapPolicy::Allow );

                for ( u64 i = 0; i < 16; ++i )
                {
                    const auto expected = i >= dst && i - dst < 8 ? src + i - dst : i;

                    SYMSALA_CHECK_EQUAL( f.load(
                        f.offset( address, i ), 1 ).numeral_u64(), expected );
                }
            } );

            const char *memcpy_case = backward
                ? "memcpy_rejects_backward_overlap"
                : "memcpy_rejects_forward_overlap";

            subtest( prefix + memcpy_case, [ = ]
            {
                MemoryFixture f( bits );
                const auto address = f.allocate( 8 );
                f.store( address, f.ctx.bv_val( 0x0807060504030201ULL, 64 ) );
                const auto dst = backward ? f.offset( address, 1 ) : address;
                const auto src = backward ? address : f.offset( address, 1 );
                const auto result = f.memory.copy( std::move( f.state ), dst, src,
                    f.pointer( 7 ), mem::OverlapPolicy::Disallow );

                f.fault( result, mem::FaultKind::OverlappingCopy );

                SYMSALA_CHECK_EQUAL( f.load( address, 8 )
                    .numeral_u64(), 0x0807060504030201ULL );
            } );
        }

        subtest( prefix + "self_copy_policy_and_uninitializedness", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            f.copy( address, address, 4, mem::OverlapPolicy::Allow );

            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 1 ) ),
                mem::FaultKind::Uninitialized );
            f.fault( f.memory.copy( std::move( f.state ), address, address,
                f.pointer( 4 ), mem::OverlapPolicy::Disallow ),
                mem::FaultKind::OverlappingCopy );
        } );

        subtest( prefix + "touching_ranges_do_not_overlap", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            f.store( address, f.ctx.bv_val( 0x12345678, 32 ) );
            f.copy( f.offset( address, 4 ), address, 4 );

            SYMSALA_CHECK_EQUAL( f.load( address, 8 )
                .numeral_u64(), 0x1234567812345678ULL );
        } );

        subtest( prefix + "copy_propagates_uninitialized_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 4, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto dst = f.allocate( 4 );
            f.store( src, f.ctx.bv_val( 0xab, 8 ) );
            f.store( f.offset( src, 3 ), f.ctx.bv_val( 0xcd, 8 ) );
            f.store( dst, f.ctx.bv_val( 0xffffffff, 32 ) );

            f.copy( dst, src, 4 );

            SYMSALA_CHECK_EQUAL( f.load( dst, 1 ).numeral_u64(), 0xabu );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( dst, 3 ), 1 ).numeral_u64(), 0xcdu );
            for ( const auto offset : { 1u, 2u } )
            {
                f.fault( f.memory.load( std::move( f.state ), f.offset( dst, offset ),
                    f.load_spec( 1 ) ), mem::FaultKind::Uninitialized );
            }
        } );

        subtest( prefix + "overlapping_move_preserves_uninitialized_cells", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 6, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            f.store( f.offset( address, 1 ), f.ctx.bv_val( 0xaa, 8 ) );
            f.store( f.offset( address, 3 ), f.ctx.bv_val( 0xbb, 8 ) );

            f.copy( f.offset( address, 1 ), address, 4, mem::OverlapPolicy::Allow );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 2 ), 1 ).numeral_u64(), 0xaau );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 4 ), 1 ).numeral_u64(), 0xbbu );

            for ( const auto offset : { 0u, 1u, 3u, 5u } )
            {
                f.fault( f.memory.load( std::move( f.state ),
                    f.offset( address, offset ), f.load_spec( 1 ) ),
                    mem::FaultKind::Uninitialized );
            }
        } );

        subtest( prefix + "symbolic_bytes_are_copied_not_aliased", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 8, mem::StorageDuration::Heap,
                mem::InitialContents::Symbolic );
            const auto dst = f.allocate( 8 );
            f.store( src, f.ctx.bv_val( 0xab, 8 ) );
            const auto expected = f.load( src, 8 );

            f.copy( dst, src, 8 );
            f.store( src, f.ctx.bv_val( 0, 64 ) );

            SYMSALA_CHECK_EXPR( f.solvers, f.load( dst, 8 ), expected );
        } );

        subtest( prefix + "copy_crosses_page_boundaries", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 600 );
            const auto dst = f.allocate( 602 );
            seed_bytes( f, src, 600 );
            f.copy( f.offset( dst, 1 ), src, 600 );

            for ( u64 i = 0; i < 600; ++i )
            {
                SYMSALA_CHECK_EQUAL( f.load(
                    f.offset( dst, i + 1 ), 1 ).numeral_u64(), i % 251 );
            }

            SYMSALA_CHECK_EQUAL( f.load( dst, 1 ).numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( dst, 601 ), 1 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "empty_copy_does_not_access_pointers", [ = ]
        {
            MemoryFixture f( bits );
            const auto empty = f.allocate( 0 );
            const auto dead = f.allocate( 1 );
            f.deallocate( dead );
            const auto symbolic = f.ctx.fresh( "unused_pointer", f.ctx.bv_sort( bits ) );

            f.copy( f.pointer( 0 ), f.pointer( 0 ), 0 );
            f.copy( symbolic, dead, 0 );
            f.copy( empty, symbolic, 0 );
            f.copy( dead, dead, 0 );
        } );

        subtest( prefix + "invalid_ranges_leave_destination_unchanged", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 4 );
            const auto dst = f.allocate( 4 );
            f.store( dst, f.ctx.bv_val( 0xabcdef, 32 ) );

            f.fault( f.memory.copy( std::move( f.state ), dst, f.offset( src, 3 ),
                f.pointer( 2 ), mem::OverlapPolicy::Allow ), mem::FaultKind::OutOfBounds );
            f.fault( f.memory.copy( std::move( f.state ), f.offset( dst, 3 ), src,
                f.pointer( 2 ), mem::OverlapPolicy::Allow ), mem::FaultKind::OutOfBounds );
            f.fault( f.memory.copy( std::move( f.state ), dst, src,
                f.pointer( f.memory.layout().max() ), mem::OverlapPolicy::Allow ),
                mem::FaultKind::OutOfBounds );
            f.fault( f.memory.copy( std::move( f.state ), dst, f.pointer( 0 ),
                f.pointer( 1 ), mem::OverlapPolicy::Allow ), mem::FaultKind::InvalidAccess );
            f.fault( f.memory.copy( std::move( f.state ), f.pointer( 0 ), src,
                f.pointer( 1 ), mem::OverlapPolicy::Allow ), mem::FaultKind::InvalidAccess );

            SYMSALA_CHECK_EQUAL( f.load( dst, 4 ).numeral_u64(), 0xabcdefu );
        } );

        subtest( prefix + "copy_checks_source_and_destination_permissions", [ = ]
        {
            MemoryFixture f( bits );
            const auto normal = f.allocate( 4 );
            mem::AllocRequest request{ .size = f.pointer( 4 ),
                .contents = mem::InitialContents::Zero,
                .permissions = { .write = false } };
            const auto readonly = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            request.permissions = { .read = false };
            const auto writeonly = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;

            f.copy( normal, readonly, 4 );
            f.copy( writeonly, normal, 4 );
            f.fault( f.memory.copy( std::move( f.state ), readonly, normal,
                f.pointer( 4 ), mem::OverlapPolicy::Allow ), mem::FaultKind::PermissionDenied );
            f.fault( f.memory.copy( std::move( f.state ), normal, writeonly,
                f.pointer( 4 ), mem::OverlapPolicy::Allow ), mem::FaultKind::PermissionDenied );
        } );

        subtest( prefix + "copy_rejects_freed_and_retired_ranges", [ = ]
        {
            MemoryFixture f( bits );
            const auto live = f.allocate( 4 );
            const auto heap = f.allocate( 4 );
            const auto stack = f.allocate_stack( 4, 7 );

            f.deallocate( heap );
            f.retire_scope( 7 );

            for ( const auto &dead : { heap, stack } )
            {
                f.fault( f.memory.copy( std::move( f.state ), live, dead, f.pointer( 4 ),
                    mem::OverlapPolicy::Allow ), mem::FaultKind::UseAfterLifetime );
                f.fault( f.memory.copy( std::move( f.state ), dead, live, f.pointer( 4 ),
                    mem::OverlapPolicy::Allow ), mem::FaultKind::UseAfterLifetime );
                f.fault( f.memory.copy( std::move( f.state ), dead, dead, f.pointer( 4 ),
                    mem::OverlapPolicy::Allow ), mem::FaultKind::UseAfterLifetime );
            }

            SYMSALA_CHECK_EQUAL( f.load( live, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_address_or_length_has_guarded_success", [ = ]
        {
            SymbolicPointerFixture f( bits );
            const auto src = f.allocate( 4 );
            const auto dst = f.allocate( 4 );
            const auto symbolic = f.ctx.fresh( "copy_pointer", f.ctx.bv_sort( bits ) );
            const auto length = f.ctx.fresh( "copy_length", f.ctx.bv_sort( bits ) );

            auto read = f.memory.copy( f.memory.fork( f.state ),
                dst, symbolic, f.pointer( 1 ), mem::OverlapPolicy::Allow );
            f.check_partition( read );
            f.equivalent( f.success_guard( read ),
                f.inside( symbolic, src, 4 ) || f.inside( symbolic, dst, 4 ) );

            auto write = f.memory.copy( f.memory.fork( f.state ),
                symbolic, src, f.pointer( 1 ), mem::OverlapPolicy::Allow );
            f.check_partition( write );
            f.equivalent( f.success_guard( write ), f.success_guard( read ) );

            auto sized = f.memory.copy( f.memory.fork( f.state ),
                dst, src, length, mem::OverlapPolicy::Allow );
            f.check_partition( sized );
            f.equivalent( f.success_guard( sized ), ule( length, f.pointer( 4 ) ) );

            SYMSALA_CHECK_EQUAL( f.load( dst, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "extent_width_is_not_truncated", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 4 );
            const auto dst = f.allocate( 4 );
            f.store( src, f.ctx.bv_val( 123, 32 ) );
            MemoryFixture::accept( f.state, f.memory.copy( std::move( f.state ),
                dst, src, f.ctx.bv_val( 4, 128 ), mem::OverlapPolicy::Disallow ) );

            SYMSALA_CHECK_EQUAL( f.load( dst, 4 ).numeral_u64(), 123u );

            const auto too_large = shl( f.ctx.bv_one( 128 ), f.ctx.bv_val( 64, 128 ) );

            f.fault( f.memory.copy( std::move( f.state ), dst, src,
                too_large, mem::OverlapPolicy::Allow ), mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "malformed_and_foreign_copy_expressions", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto wrong_width = f.ctx.bv_val( 1, bits + 8 );
            const auto boolean = f.ctx.bool_val( false );

            f.incomplete( f.memory.copy( std::move( f.state ),
                wrong_width, address, f.pointer( 0 ), mem::OverlapPolicy::Allow ) );
            f.incomplete( f.memory.copy( std::move( f.state ),
                address, wrong_width, f.pointer( 0 ), mem::OverlapPolicy::Allow ) );
            f.incomplete( f.memory.copy( std::move( f.state ),
                boolean, address, f.pointer( 0 ), mem::OverlapPolicy::Allow ) );
            f.incomplete( f.memory.copy( std::move( f.state ),
                address, address, boolean, mem::OverlapPolicy::Allow ) );

            SYMSALA_CHECK_THROWS_AS( f.memory.copy( std::move( f.state ), address,
                Expr{}, f.pointer( 0 ), mem::OverlapPolicy::Allow ), exc::Error );

            smt::Context other( smt::ProviderKind::Z3 );
            const auto foreign = other.terms().bv_val( 0, bits );

            SYMSALA_CHECK_THROWS_AS( f.memory.copy( std::move( f.state ), foreign,
                address, f.pointer( 0 ), mem::OverlapPolicy::Allow ), exc::Error );
        } );

        subtest( prefix + "copy_at_last_address_cannot_wrap", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( f.memory.layout().max() - 2,
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto dst = f.allocate( 2 );
            f.store( src, f.ctx.bv_val( 0x1234, 16 ) );

            f.copy( dst, src, 2 );

            SYMSALA_CHECK_EQUAL( f.load( dst, 2 ).numeral_u64(), 0x1234u );
            SYMSALA_CHECK_EQUAL( f.load( f.pointer(
                f.memory.layout().max() ), 1 ).numeral_u64(), 0x12u );

            f.fault( f.memory.copy( std::move( f.state ),
                f.pointer( f.memory.layout().max() ), src, f.pointer( 2 ),
                mem::OverlapPolicy::Allow ), mem::FaultKind::OutOfBounds );
        } );

        for ( const auto backward : { false, true } )
        {
            const char *forked_cross_page_case = backward
                ? "forked_cross_page_backward_move"
                : "forked_cross_page_forward_move";

            subtest( prefix + forked_cross_page_case, [ = ]
            {
                MemoryFixture f( bits );
                const auto address = f.allocate( 300,
                    mem::StorageDuration::Heap, mem::InitialContents::Symbolic );
                auto child = f.memory.fork( f.state );
                const u64 dst = backward ? 1 : 0;
                const u64 src = backward ? 0 : 1;

                MemoryFixture::accept( child, f.memory.copy( std::move( child ),
                    f.offset( address, dst ), f.offset( address, src ), f.pointer( 299 ),
                    mem::OverlapPolicy::Allow ) );

                for ( u64 i = 0; i < 300; ++i )
                {
                    const auto index = i >= dst && i - dst < 299 ? src + i - dst : i;
                    const auto expected = f.load( f.offset( address, index ), 1 );
                    const auto actual = MemoryFixture::accept( child,
                        f.memory.load( std::move( child ), f.offset( address, i ),
                        f.load_spec( 1 ) ) );

                    SYMSALA_CHECK_EXPR( f.solvers, actual, expected );
                }
            } );
        }

        subtest( prefix + "copy_is_path_local", [ = ]
        {
            MemoryFixture f( bits );
            const auto src = f.allocate( 4 );
            const auto dst = f.allocate( 4 );
            f.store( src, f.ctx.bv_val( 42, 32 ) );
            f.store( dst, f.ctx.bv_val( 17, 32 ) );
            auto child = f.memory.fork( f.state );

            MemoryFixture::accept( child, f.memory.copy( std::move( child ), dst, src,
                f.pointer( 4 ), mem::OverlapPolicy::Disallow ) );
            const auto copied = MemoryFixture::accept( child,
                f.memory.load( std::move( child ), dst, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( copied.numeral_u64(), 42u );
            SYMSALA_CHECK_EQUAL( f.load( dst, 4 ).numeral_u64(), 17u );
            SYMSALA_CHECK_EQUAL( f.load( src, 4 ).numeral_u64(), 42u );
        } );

        for ( const auto move : { false, true } )
        {
            subtest( prefix + ( move ? "MEMMOVE_instruction" : "MEMCPY_instruction" ), [ = ]
            {
                EvaluatorFixture f( { bits / 8, bits / 8, 1 }, {}, bits );
                const auto src = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.value( 4, bits ) } );
                const auto dst = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.value( 4, bits ) } );

                f.memory->store( *f.state, src, 4, f.value( 0xabcdef, 32 ) );
                f.set_local( 0, dst );
                f.set_local( 1, src );
                f.set_local( 2, 4 );
                f.add( move ? Opcode::MEMMOVE : Opcode::MEMCPY, {
                    { 0, Descriptor::LOCAL },
                    { 1, Descriptor::LOCAL },
                    { 2, Descriptor::LOCAL } } );

                const auto result = f.evaluator->step( *f.state );

                SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
                SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
                SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, dst, 4 )
                    .numeral_u64(), 0xabcdefu );
                SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, src, 4 )
                    .numeral_u64(), 0xabcdefu );
            } );
        }

        subtest( prefix + "instruction_overlap_and_failure_state", [ = ]
        {
            EvaluatorFixture f( { bits / 8, bits / 8, bits / 8 }, {}, bits );
            const auto address = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 8, bits ) } );

            f.memory->store( *f.state, address, 8, f.value( 0x0807060504030201ULL, 64 ) );
            f.set_local( 0, address + f.value( 1, bits ) );
            f.set_local( 1, address );
            f.set_local( 2, 7 );
            f.add( Opcode::MEMCPY, {
                { 0, Descriptor::LOCAL },
                { 1, Descriptor::LOCAL },
                { 2, Descriptor::LOCAL } } );

            SYMSALA_CHECK_THROWS_AS( f.evaluator->step( *f.state ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, address, 8 )
                .numeral_u64(), 0x0807060504030201ULL );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );

            f.add( Opcode::MEMMOVE, {
                { 0, Descriptor::LOCAL },
                { 1, Descriptor::LOCAL },
                { 2, Descriptor::LOCAL } } );
            f.pc( 0, 1 );

            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, address, 8 )
                .numeral_u64(), 0x0706050403020101ULL );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 1u );
        } );
    }
}

} // namespace sala::sym::test
