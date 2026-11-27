#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/symbolic_pointer.hpp"
#include "eval/fixture/evaluator.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( fill_preserves_surrounding_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        f.store( address, f.ctx.bv_val( 0xffffffffffffffffULL, 64 ) );
        f.fill( f.offset( address, 2 ), f.ctx.bv_val( 0xab, 8 ), 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 8 ).numeral_u64(),
            .expected = 0xffffababababffffULL,
        } );
    } );
}

SYMSALA_TEST( fill_initializes_only_the_requested_range )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        f.fill( f.offset( address, 2 ), f.ctx.bv_val( 0x7b, 8 ), 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 2 ), 4 ).numeral_u64(),
            .expected = 0x7b7b7b7bu,
        } );

        for ( const auto offset : { 0u, 1u, 6u, 7u } )
        {
            const auto byte = f.memory.load( f.memory.fork( f.state ),
                f.offset( address, offset ), f.load_spec( 1 ) );

            f.check_fault( {
                .step = byte,
                .expected = mem::FaultKind::Uninitialized,
            } );
        }
    } );
}

SYMSALA_TEST( fill_crosses_page_boundaries )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 602 );
        f.fill( f.offset( address, 1 ), f.ctx.bv_val( 0xff, 8 ), 600 );

        for ( u64 offset = 0; offset < 602; ++offset )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( f.offset( address, offset ), 1 ).numeral_u64(),
                .expected = offset == 0 || offset == 601 ? 0u : 0xffu,
            } );
        }
    } );
}

SYMSALA_TEST( fill_repeats_the_same_symbolic_byte )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto byte = f.ctx.fresh( "fill_byte", f.ctx.bv_sort( 8 ) );
        const auto pair = sala::sym::concat( byte, byte );
        const auto expected = sala::sym::concat( pair, pair );

        f.fill( address, byte, 4 );

        for ( u64 offset = 0; offset < 4; ++offset )
        {
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = f.load( f.offset( address, offset ), 1 ),
                .expected = byte,
            } );
        }
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = expected,
        } );
    } );
}

SYMSALA_TEST( fill_simplifies_the_byte_value )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto byte = f.ctx.bv_ones( 8 ) + f.ctx.bv_one( 8 );

        f.store( address, f.ctx.bv_val( 0xffffffff, 32 ) );
        f.fill( address, byte, 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( fill_empty_range_does_not_access_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto kind : { 0u, 1u, 2u, 3u } )
        {
            subtest( std::to_string( bits ) + '_' + std::to_string( kind ), [ = ]
            {
                MemoryFixture f( bits );

                const auto empty = f.allocate( 0 );
                const auto dead = f.allocate( 4 );
                const auto symbolic = f.symbolic_pointer( "unused_fill" );
                const auto address = kind == 0
                    ? f.pointer( 0 )
                    : kind == 1
                        ? empty
                        : kind == 2
                            ? dead
                            : symbolic;
                const auto byte = f.ctx.bv_val( 0xab, 8 );
                f.deallocate( dead );

                const auto step = f.memory.fill(
                    f.memory.fork( f.state ), address, byte, f.pointer( 0 ) );

                SYMSALA_CHECK_EQUAL( {
                    .actual = step.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK( step.first.guard.is_true() );
                SYMSALA_CHECK( step.first.is_success() );
            } );
        }
    } );
}

SYMSALA_TEST( fill_invalid_ranges_are_atomic )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto kind : { 0u, 1u, 2u } )
        {
            subtest( std::to_string( bits ) + '_' + std::to_string( kind ), [ = ]
            {
                MemoryFixture f( bits );

                const auto address = f.allocate( 4 );
                const auto next = f.allocate( 4 );
                const auto byte = f.ctx.bv_val( 0xff, 8 );
                const auto destination = kind == 0
                    ? f.offset( address, 3 )
                    : kind == 1
                        ? address
                        : f.pointer( 0 );
                const auto length = f.pointer( kind == 0
                    ? 2
                    : kind == 1
                        ? f.memory.layout().max()
                        : 1 );
                const auto expected = kind == 2
                    ? mem::FaultKind::InvalidAccess
                    : mem::FaultKind::OutOfBounds;
                f.store( address, f.ctx.bv_val( 17, 32 ) );

                const auto step = f.memory.fill(
                    std::move( f.state ), destination, byte, length );

                f.check_fault( {
                    .step = step,
                    .expected = expected,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.load( address, 4 ).numeral_u64(),
                    .expected = 17u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.load( next, 4 ).numeral_u64(),
                    .expected = 0u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( fill_rejects_retired_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto stack : { false, true } )
        {
            subtest( std::to_string( bits ) + ( stack
                ? "_stack"
                : "_heap" ), [ = ]
            {
                MemoryFixture f( bits );

                const auto address = stack
                    ? f.allocate_stack( 4, 7 )
                    : f.allocate( 4 );
                const auto byte = f.ctx.bv_val( 1, 8 );

                if ( stack )
                    f.retire_scope( 7 );
                else
                    f.deallocate( address );

                const auto step = f.memory.fill(
                    std::move( f.state ), address, byte, f.pointer( 4 ) );

                f.check_fault( {
                    .step = step,
                    .expected = mem::FaultKind::UseAfterLifetime,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( fill_rejects_read_only_storage_without_changing_it )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate_with_permissions( 4, { .write = false } );
        const auto byte = f.ctx.bv_val( 1, 8 );

        const auto step = f.memory.fill(
            std::move( f.state ), address, byte, f.pointer( 4 ) );

        f.check_fault( {
            .step = step,
            .expected = mem::FaultKind::PermissionDenied,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( fill_accepts_write_only_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate_with_permissions( 4, { .read = false } );
        const auto byte = f.ctx.bv_val( 1, 8 );

        const auto step = f.memory.fill(
            std::move( f.state ), address, byte, f.pointer( 4 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( step.first.guard.is_true() );
        SYMSALA_CHECK( step.first.is_success() );
    } );
}

SYMSALA_TEST( fill_symbolic_address_has_guarded_success )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto base = f.allocate( 4 );
        const auto address = f.address();
        const auto byte = f.ctx.bv_val( 1, 8 );

        auto step = f.memory.fill(
            f.memory.fork( f.state ), address, byte, f.pointer( 1 ) );

        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = f.inside( address, base, 4 ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( base, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( fill_symbolic_extent_has_guarded_success )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto length = f.extent();
        const auto byte = f.ctx.bv_val( 1, 8 );

        auto step = f.memory.fill(
            f.memory.fork( f.state ), address, byte, length );

        f.check_partition( step );
        f.check_equivalent( {
            .actual = f.success_guard( step ),
            .expected = ule( length, f.pointer( 4 ) ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( fill_accepts_a_wider_extent_expression )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto byte = f.ctx.bv_val( 0xab, 8 );
        const auto length = f.ctx.bv_val( 4, 128 );

        auto step = f.memory.fill(
            std::move( f.state ), address, byte, length );
        MemoryFixture::accept( f.state, std::move( step ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0xababababu,
        } );
    } );
}

SYMSALA_TEST( fill_does_not_truncate_a_huge_extent )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto byte = f.ctx.bv_val( 0xab, 8 );
        const auto length = bv_power_of_two( f.ctx, 64, 128 );
        f.store( address, f.ctx.bv_val( 17, 32 ) );

        const auto step = f.memory.fill(
            std::move( f.state ), address, byte, length );

        f.check_fault( {
            .step = step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 17u,
        } );
    } );
}

SYMSALA_TEST( fill_rejects_malformed_inputs_even_for_zero_length )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto kind : { 0u, 1u, 2u, 3u, 4u } )
        {
            subtest( std::to_string( bits ) + '_' + std::to_string( kind ), [ = ]
            {
                MemoryFixture f( bits );

                const auto base = f.allocate( 4 );
                const auto boolean = f.ctx.FALSE;
                const auto address = kind == 2
                    ? f.ctx.bv_zero( bits + 8 )
                    : kind == 3
                        ? boolean
                        : base;
                const auto byte = kind == 0
                    ? f.ctx.bv_val( 0xab, 16 )
                    : kind == 1
                        ? boolean
                        : f.ctx.bv_val( 1, 8 );
                const auto length = kind == 4
                    ? boolean
                    : f.pointer( 0 );

                const auto step = f.memory.fill(
                    std::move( f.state ), address, byte, length );

                f.check_incomplete( {
                    .step = step,
                    .expected = mem::IncompleteKind::Unsupported,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( fill_rejects_invalid_or_foreign_byte_expressions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto foreign : { false, true } )
        {
            subtest( std::to_string( bits ) + ( foreign
                ? "_foreign"
                : "_invalid" ), [ = ]
            {
                MemoryFixture f( bits );

                smt::Context other( smt::ProviderKind::Z3 );
                const auto address = f.allocate( 4 );
                const auto byte = foreign
                    ? other.terms().bv_val( 1, 8 )
                    : Expr{};
                const auto length = f.pointer( 0 );

                SYMSALA_CHECK_THROWS_AS( exc::Error,
                    f.memory.fill( std::move( f.state ), address, byte, length ) );
            } );
        }
    } );
}

SYMSALA_TEST( fill_accepts_the_last_address )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );
        const auto byte = f.ctx.bv_val( 0xab, 8 );

        f.fill( last, byte, 1 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( last, 1 ).numeral_u64(),
            .expected = 0xabu,
        } );
    } );
}

SYMSALA_TEST( fill_at_last_address_does_not_wrap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );
        const auto byte = f.ctx.bv_zero( 8 );
        f.store( last, f.ctx.bv_val( 0xab, 8 ) );

        const auto step = f.memory.fill(
            std::move( f.state ), last, byte, f.pointer( 2 ) );

        f.check_fault( {
            .step = step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( last, 1 ).numeral_u64(),
            .expected = 0xabu,
        } );
    } );
}

SYMSALA_TEST( fill_is_path_local )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Symbolic );
        const auto original = f.load( address, 4 );
        const auto byte = f.ctx.bv_val( 7, 8 );
        auto child = f.memory.fork( f.state );

        auto step = f.memory.fill(
            std::move( child ), address, byte, f.pointer( 4 ) );

        MemoryFixture::accept( child, std::move( step ) );

        const auto filled = MemoryFixture::accept( child,
            f.memory.load( std::move( child ), address, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = filled.numeral_u64(),
            .expected = 0x07070707u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = original,
        } );
    } );
}

SYMSALA_TEST( fill_memset_instruction_applies_immediately )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ), 1, 1 }, {}, bits );

        const auto address = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.set_local( 0, address );
        f.set_local( 1, 0x55 );
        f.set_local( 2, 4 );
        f.add( Opcode::MEMSET, { { 0, Descriptor::LOCAL },
            { 1, Descriptor::LOCAL }, { 2, Descriptor::LOCAL } } );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, address, 4 ).numeral_u64(),
            .expected = 0x55555555u,
        } );
    } );
}

SYMSALA_TEST( fill_memset_instruction_rejects_bad_ranges_without_changes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { pointer_bytes( bits ), 1, 1 }, {}, bits );

        const auto address = f.memory->allocate( *f.state,
            mem::AllocRequest{ .size = f.value( 4, bits ) } );
        f.memory->store( *f.state, address, 4, f.value( 0x55555555, 32 ) );
        f.set_local( 0, address );
        f.set_local( 1, 0xff );
        f.set_local( 2, 5 );
        f.add( Opcode::MEMSET, { { 0, Descriptor::LOCAL },
            { 1, Descriptor::LOCAL }, { 2, Descriptor::LOCAL } } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.evaluator->step( *f.state ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, address, 4 ).numeral_u64(),
            .expected = 0x55555555u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

} // namespace sala::sym::test
