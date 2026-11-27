#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/symbolic_pointer.hpp"
#include "eval/fixture/evaluator.hpp"

namespace sala::sym::test
{

void seed_bytes( MemoryFixture &f, const Expr &address, u64 count )
{
    for ( u64 i = 0; i < count; ++i )
        f.store( f.offset( address, i ), f.ctx.bv_val( i % 251, 8 ) );
}

SYMSALA_TEST( copy_preserves_source_and_surrounding_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 8 );
        const auto dst = f.allocate( 8 );
        f.store( src, f.ctx.bv_val( 0x8877665544332211ULL, 64 ) );
        f.store( dst, f.ctx.bv_val( 0xeeeeeeeeeeeeeeeeULL, 64 ) );

        f.copy( f.offset( dst, 2 ), f.offset( src, 1 ), 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( src, 8 ).numeral_u64(),
            .expected = 0x8877665544332211ULL,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 8 ).numeral_u64(),
            .expected = 0xeeee55443322eeeeULL,
        } );
    } );
}

SYMSALA_TEST( copy_memmove_preserves_overlapping_source_snapshots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto backward : { false, true } )
        {
            const char *memmove_case = backward
                ? "memmove_backward_snapshot"
                : "memmove_forward_snapshot";

            subtest( memmove_case, [ = ]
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
                    const auto expected = i >= dst && i - dst < 8
                        ? src + i - dst
                        : i;

                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.load( f.offset( address, i ), 1 ).numeral_u64(),
                        .expected = expected,
                    } );
                }
            } );

        }
    } );
}

SYMSALA_TEST( copy_memcpy_rejects_overlapping_ranges )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto backward : { false, true } )
        {
            const char *memcpy_case = backward
                ? "memcpy_rejects_backward_overlap"
                : "memcpy_rejects_forward_overlap";

            subtest( memcpy_case, [ = ]
            {
                MemoryFixture f( bits );

                const auto address = f.allocate( 8 );
                f.store( address, f.ctx.bv_val( 0x0807060504030201ULL, 64 ) );
                const auto dst = backward
                    ? f.offset( address, 1 )
                    : address;
                const auto src = backward
                    ? address
                    : f.offset( address, 1 );

                const auto result = f.memory.copy( std::move( f.state ),
                    dst, src, f.pointer( 7 ), mem::OverlapPolicy::Disallow );

                f.check_fault( {
                    .step = result,
                    .expected = mem::FaultKind::OverlappingCopy,
                } );

                SYMSALA_CHECK_EQUAL( {
                    .actual = f.load( address, 8 ).numeral_u64(),
                    .expected = 0x0807060504030201ULL,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( copy_self_copy_policy_and_uninitializedness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        f.copy( address, address, 4, mem::OverlapPolicy::Allow );
        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        const auto overlapping_copy_step = f.memory.copy( std::move( f.state ),
            address, address, f.pointer( 4 ), mem::OverlapPolicy::Disallow );

        f.check_fault( {
            .step = overlapping_copy_step,
            .expected = mem::FaultKind::OverlappingCopy,
        } );
    } );
}

SYMSALA_TEST( copy_touching_ranges_do_not_overlap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        f.store( address, f.ctx.bv_val( 0x12345678, 32 ) );
        f.copy( f.offset( address, 4 ), address, 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 8 )
                .numeral_u64(),
            .expected = 0x1234567812345678ULL,
        } );
    } );
}

SYMSALA_TEST( copy_propagates_uninitialized_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto dst = f.allocate( 4 );
        f.store( src, f.ctx.bv_val( 0xab, 8 ) );
        f.store( f.offset( src, 3 ), f.ctx.bv_val( 0xcd, 8 ) );
        f.store( dst, f.ctx.bv_val( 0xffffffff, 32 ) );

        f.copy( dst, src, 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 1 ).numeral_u64(),
            .expected = 0xabu,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( dst, 3 ), 1 ).numeral_u64(),
            .expected = 0xcdu,
        } );
        for ( const auto offset : { 1u, 2u } )
        {
            const auto uninitialized_step = f.memory.load( std::move( f.state ),
                f.offset( dst, offset ), f.load_spec( 1 ) );

            f.check_fault( {
                .step = uninitialized_step,
                .expected = mem::FaultKind::Uninitialized,
            } );
        }
    } );
}

SYMSALA_TEST( copy_overlapping_move_preserves_uninitialized_cells )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 6, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        f.store( f.offset( address, 1 ), f.ctx.bv_val( 0xaa, 8 ) );
        f.store( f.offset( address, 3 ), f.ctx.bv_val( 0xbb, 8 ) );

        f.copy( f.offset( address, 1 ), address, 4, mem::OverlapPolicy::Allow );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 2 ), 1 ).numeral_u64(),
            .expected = 0xaau,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 4 ), 1 ).numeral_u64(),
            .expected = 0xbbu,
        } );

        for ( const auto offset : { 0u, 1u, 3u, 5u } )
        {
            const auto uninitialized_step = f.memory.load( std::move( f.state ),
                f.offset( address, offset ), f.load_spec( 1 ) );

            f.check_fault( {
                .step = uninitialized_step,
                .expected = mem::FaultKind::Uninitialized,
            } );
        }
    } );
}

SYMSALA_TEST( copy_symbolic_bytes_are_copied_not_aliased )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 8, mem::StorageDuration::Heap,
            mem::InitialContents::Symbolic );
        const auto dst = f.allocate( 8 );
        f.store( src, f.ctx.bv_val( 0xab, 8 ) );
        const auto expected = f.load( src, 8 );

        f.copy( dst, src, 8 );
        f.store( src, f.ctx.bv_val( 0, 64 ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( dst, 8 ),
            .expected = expected,
        } );
    } );
}

SYMSALA_TEST( copy_crosses_page_boundaries )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 600 );
        const auto dst = f.allocate( 602 );
        seed_bytes( f, src, 600 );
        f.copy( f.offset( dst, 1 ), src, 600 );

        for ( u64 i = 0; i < 600; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( f.offset( dst, i + 1 ), 1 ).numeral_u64(),
                .expected = i % 251,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 1 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( dst, 601 ), 1 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( copy_empty_copy_does_not_access_pointers )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto empty = f.allocate( 0 );
        const auto dead = f.allocate( 1 );
        f.deallocate( dead );
        const auto symbolic = f.symbolic_pointer( "unused_pointer" );

        f.copy( f.pointer( 0 ), f.pointer( 0 ), 0 );
        f.copy( symbolic, dead, 0 );
        f.copy( empty, symbolic, 0 );
        f.copy( dead, dead, 0 );
    } );
}

SYMSALA_TEST( copy_invalid_ranges_leave_destination_unchanged )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 4 );
        const auto dst = f.allocate( 4 );
        f.store( dst, f.ctx.bv_val( 0xabcdef, 32 ) );

        const auto out_of_bounds_step = f.memory.copy( std::move( f.state ),
            dst, f.offset( src, 3 ), f.pointer( 2 ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        const auto out_of_bounds_step_2 = f.memory.copy( std::move( f.state ),
            f.offset( dst, 3 ), src, f.pointer( 2 ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = out_of_bounds_step_2,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        const auto out_of_bounds_step_3 = f.memory.copy( std::move( f.state ), dst,
            src, f.pointer( f.memory.layout().max() ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = out_of_bounds_step_3,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        const auto invalid_access_step = f.memory.copy( std::move( f.state ),
            dst, f.pointer( 0 ), f.pointer( 1 ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        const auto invalid_access_step_2 = f.memory.copy( std::move( f.state ),
            f.pointer( 0 ), src, f.pointer( 1 ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = invalid_access_step_2,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 4 ).numeral_u64(),
            .expected = 0xabcdefu,
        } );
    } );
}

SYMSALA_TEST( copy_checks_source_and_destination_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto normal = f.allocate( 4 );
        const auto readonly = f.allocate_with_permissions( 4, { .write = false } );
        const auto writeonly = f.allocate_with_permissions( 4, { .read = false } );

        f.copy( normal, readonly, 4 );
        f.copy( writeonly, normal, 4 );

        const auto permission_denied_step = f.memory.copy( std::move( f.state ),
            readonly, normal, f.pointer( 4 ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = permission_denied_step,
            .expected = mem::FaultKind::PermissionDenied,
        } );

        const auto permission_denied_step_2 = f.memory.copy( std::move( f.state ),
            normal, writeonly, f.pointer( 4 ), mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = permission_denied_step_2,
            .expected = mem::FaultKind::PermissionDenied,
        } );
    } );
}

SYMSALA_TEST( copy_rejects_freed_and_retired_ranges )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto live = f.allocate( 4 );
        const auto heap = f.allocate( 4 );
        const auto stack = f.allocate_stack( 4, 7 );

        f.deallocate( heap );
        f.retire_scope( 7 );

        for ( const auto &dead : { heap, stack } )
        {
            const auto use_after_lifetime_step = f.memory.copy( std::move( f.state ),
                live, dead, f.pointer( 4 ), mem::OverlapPolicy::Allow );

            f.check_fault( {
                .step = use_after_lifetime_step,
                .expected = mem::FaultKind::UseAfterLifetime,
            } );

            const auto use_after_lifetime_step_2 = f.memory.copy( std::move( f.state ),
                dead, live, f.pointer( 4 ), mem::OverlapPolicy::Allow );

            f.check_fault( {
                .step = use_after_lifetime_step_2,
                .expected = mem::FaultKind::UseAfterLifetime,
            } );

            const auto use_after_lifetime_step_3 = f.memory.copy( std::move( f.state ),
                dead, dead, f.pointer( 4 ), mem::OverlapPolicy::Allow );

            f.check_fault( {
                .step = use_after_lifetime_step_3,
                .expected = mem::FaultKind::UseAfterLifetime,
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( live, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( copy_symbolic_address_or_length_has_guarded_success )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto src = f.allocate( 4 );
        const auto dst = f.allocate( 4 );
        const auto symbolic = f.symbolic_pointer( "copy_pointer" );
        const auto length = f.symbolic_pointer( "copy_length" );

        auto read = f.memory.copy( f.memory.fork( f.state ),
            dst, symbolic, f.pointer( 1 ), mem::OverlapPolicy::Allow );

        f.check_partition( read );
        f.check_equivalent( {
            .actual = f.success_guard( read ),
            .expected = f.inside( symbolic, src, 4 ) || f.inside( symbolic, dst, 4 ),
        } );

        auto write = f.memory.copy( f.memory.fork( f.state ),
            symbolic, src, f.pointer( 1 ), mem::OverlapPolicy::Allow );

        f.check_partition( write );
        f.check_equivalent( {
            .actual = f.success_guard( write ),
            .expected = f.success_guard( read ),
        } );

        auto sized = f.memory.copy( f.memory.fork( f.state ),
            dst, src, length, mem::OverlapPolicy::Allow );

        f.check_partition( sized );
        f.check_equivalent( {
            .actual = f.success_guard( sized ),
            .expected = ule( length, f.pointer( 4 ) ),
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( copy_extent_width_is_not_truncated )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 4 );
        const auto dst = f.allocate( 4 );
        f.store( src, f.ctx.bv_val( 123, 32 ) );
        MemoryFixture::accept( f.state, f.memory.copy( std::move( f.state ),
            dst, src, f.ctx.bv_val( 4, 128 ), mem::OverlapPolicy::Disallow ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 4 ).numeral_u64(),
            .expected = 123u,
        } );

        const auto too_large = bv_power_of_two( f.ctx, 64, 128 );

        const auto out_of_bounds_step = f.memory.copy( std::move( f.state ),
            dst, src, too_large, mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

SYMSALA_TEST( copy_malformed_and_foreign_copy_expressions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto wrong_width = f.ctx.bv_val( 1, bits + 8 );
        const auto boolean = f.ctx.bool_val( false );

        const auto unsupported_step = f.memory.copy( std::move( f.state ),
            wrong_width, address, f.pointer( 0 ), mem::OverlapPolicy::Allow );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_2 = f.memory.copy( std::move( f.state ),
            address, wrong_width, f.pointer( 0 ), mem::OverlapPolicy::Allow );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_3 = f.memory.copy( std::move( f.state ),
            boolean, address, f.pointer( 0 ), mem::OverlapPolicy::Allow );

        f.check_incomplete( {
            .step = unsupported_step_3,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_4 = f.memory.copy( std::move( f.state ),
            address, address, boolean, mem::OverlapPolicy::Allow );

        f.check_incomplete( {
            .step = unsupported_step_4,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.copy( std::move( f.state ), address,
                Expr{}, f.pointer( 0 ), mem::OverlapPolicy::Allow ) );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto foreign = other.terms().bv_val( 0, bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.copy( std::move( f.state ), foreign,
                address, f.pointer( 0 ), mem::OverlapPolicy::Allow ) );
    } );
}

SYMSALA_TEST( copy_at_last_address_cannot_wrap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( f.memory.layout().max() - 2,
            mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
        const auto dst = f.allocate( 2 );
        f.store( src, f.ctx.bv_val( 0x1234, 16 ) );

        f.copy( dst, src, 2 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 2 ).numeral_u64(),
            .expected = 0x1234u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.pointer(
                f.memory.layout().max() ), 1 ).numeral_u64(),
            .expected = 0x12u,
        } );

        const auto out_of_bounds_step = f.memory.copy( std::move( f.state ),
            f.pointer( f.memory.layout().max() ), src, f.pointer( 2 ),
            mem::OverlapPolicy::Allow );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

SYMSALA_TEST( copy_forked_cross_page_moves_preserve_parent_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto backward : { false, true } )
        {
            const char *forked_cross_page_case = backward
                ? "forked_cross_page_backward_move"
                : "forked_cross_page_forward_move";

            subtest( forked_cross_page_case, [ = ]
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
                    const auto index = i >= dst && i - dst < 299
                        ? src + i - dst
                        : i;
                    const auto expected = f.load( f.offset( address, index ), 1 );

                    const auto actual = MemoryFixture::accept( child,
                        f.memory.load( std::move( child ), f.offset( address, i ),
                        f.load_spec( 1 ) ) );

                    SYMSALA_CHECK_EXPR( f.solvers, {
                        .actual = actual,
                        .expected = expected,
                    } );
                }
            } );
        }
    } );
}

SYMSALA_TEST( copy_is_path_local )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 4 );
        const auto dst = f.allocate( 4 );
        f.store( src, f.ctx.bv_val( 42, 32 ) );
        f.store( dst, f.ctx.bv_val( 17, 32 ) );
        auto child = f.memory.fork( f.state );

        MemoryFixture::accept( child, f.memory.copy( std::move( child ),
            dst, src, f.pointer( 4 ), mem::OverlapPolicy::Disallow ) );

        const auto copied = MemoryFixture::accept( child,
            f.memory.load( std::move( child ), dst, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = copied.numeral_u64(),
            .expected = 42u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( dst, 4 ).numeral_u64(),
            .expected = 17u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( src, 4 ).numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( copy_memmove_instruction )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto move : { false, true } )
        {
            subtest( ( move
                ? "MEMMOVE_instruction"
                : "MEMCPY_instruction" ), [ = ]
            {
                EvaluatorFixture f( { pointer_bytes( bits ),
                    pointer_bytes( bits ), 1 }, {}, bits );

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
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state->frame().loc.instr,
                    .expected = 0u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.memory->load( *f.state, dst, 4 )
                        .numeral_u64(),
                    .expected = 0xabcdefu,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.memory->load( *f.state, src, 4 )
                        .numeral_u64(),
                    .expected = 0xabcdefu,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( copy_instruction_overlap_and_failure_state )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ),
            pointer_bytes( bits ), pointer_bytes( bits ) }, {}, bits );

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

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.evaluator->step( *f.state ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, address, 8 ).numeral_u64(),
            .expected = 0x0807060504030201ULL,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );

        f.add( Opcode::MEMMOVE, {
            { 0, Descriptor::LOCAL },
            { 1, Descriptor::LOCAL },
            { 2, Descriptor::LOCAL } } );
        f.pc( 0, 1 );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, address, 8 ).numeral_u64(),
            .expected = 0x0706050403020101ULL,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
