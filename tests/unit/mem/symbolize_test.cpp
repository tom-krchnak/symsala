#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/symbolic_pointer.hpp"
#include "eval/fixture/evaluator.hpp"

#include <array>

namespace sala::sym::test
{

void check_can_differ( MemoryFixture &f, const Expr &lhs, const Expr &rhs )
{
    auto solver = f.solvers.create();
    solver.add( lhs != rhs );
    SYMSALA_CHECK_EQUAL( {
        .actual = solver.check(),
        .expected = smt::SolverStatus::SAT,
    } );
}

SYMSALA_TEST( symbolize_initializes_bytes_and_repeated_reads_are_stable )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );

        f.symbolize( address, 4 );
        const auto first = f.load( address, 4 );
        const auto second = f.load( address, 4 );

        SYMSALA_CHECK( !first.is_numeral() );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.width(),
            .expected = 32u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = first,
            .expected = second,
        } );
    } );
}

SYMSALA_TEST( symbolize_symbolic_bytes_are_independent_not_a_repeated_byte )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 2 );
        f.symbolize( address, 2 );
        const auto first = f.load( address, 1 );
        const auto second = f.load( f.offset( address, 1 ), 1 );

        check_can_differ( f, first, second );

        auto solver = f.solvers.create();
        solver.add( first == second );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
    } );
}

SYMSALA_TEST( symbolize_every_call_creates_new_symbolic_values )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        f.symbolize( address, 4 );
        const auto old = f.load( address, 4 );
        f.symbolize( address, 4 );
        const auto fresh = f.load( address, 4 );

        check_can_differ( f, old, fresh );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = fresh,
        } );
    } );
}

SYMSALA_TEST( symbolize_preserves_surrounding_bytes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        f.store( address, f.ctx.bv_val( 0xffffffffffffffffULL, 64 ) );
        f.symbolize( f.offset( address, 2 ), 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 2 ).numeral_u64(),
            .expected = 0xffffu,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 6 ), 2 ).numeral_u64(),
            .expected = 0xffffu,
        } );
        SYMSALA_CHECK( !f.load( f.offset( address, 2 ), 4 ).is_numeral() );
    } );
}

SYMSALA_TEST( symbolize_crosses_page_boundaries )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 602 );
        f.symbolize( f.offset( address, 1 ), 600 );

        constexpr std::array offsets = { 1u, 254u, 255u, 256u, 257u, 600u };
        auto solver = f.solvers.create();
        for ( const auto offset : offsets )
        {
            const auto byte = f.load( f.offset( address, offset ), 1 );

            SYMSALA_CHECK( !byte.is_numeral() );

            solver.add( byte == f.ctx.bv_val( offset % 251, 8 ) );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 1 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 601 ), 1 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolize_empty_symbolize_does_not_touch_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto empty = f.allocate( 0 );
        const auto dead = f.allocate( 4 );
        f.deallocate( dead );
        const auto symbolic = f.symbolic_pointer( "unused_range" );

        f.symbolize( f.pointer( 0 ), 0 );
        f.symbolize( empty, 0 );
        f.symbolize( dead, 0 );
        f.symbolize( symbolic, 0 );
        f.symbolize( address, 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolize_invalid_symbolize_range_leaves_values_unchanged )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Symbolic );
        const auto old = f.load( address, 4 );

        const auto out_of_bounds_step = f.memory.symbolize( std::move( f.state ),
            f.offset( address, 3 ), f.pointer( 2 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        const auto invalid_access_step = f.memory.symbolize(
            std::move( f.state ), f.pointer( 0 ), f.pointer( 1 ) );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = old,
        } );
    } );
}

SYMSALA_TEST( symbolize_checks_lifetime_and_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto heap = f.allocate( 4 );
        const auto stack = f.allocate_stack( 4, 7 );
        f.deallocate( heap );
        f.retire_scope( 7 );

        for ( const auto &dead : { heap, stack } )
        {
            f.check_fault( {
                .step = f.memory.symbolize( std::move( f.state ), dead,
                    f.pointer( 4 ) ),
                .expected = mem::FaultKind::UseAfterLifetime,
            } );
        }

        const auto readonly = f.allocate_with_permissions( 4, { .write = false } );
        const auto permission_denied_step = f.memory.symbolize(
            std::move( f.state ), readonly, f.pointer( 4 ) );

        f.check_fault( {
            .step = permission_denied_step,
            .expected = mem::FaultKind::PermissionDenied,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( readonly, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolize_guards_symbolic_and_rejects_malformed_ranges )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        SymbolicPointerFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto symbolic = f.symbolic_pointer( "range_address" );
        const auto boolean = f.ctx.bool_val( false );

        auto write = f.memory.symbolize(
            f.memory.fork( f.state ), symbolic, f.pointer( 1 ) );

        f.check_partition( write );
        f.check_equivalent( {
            .actual = f.success_guard( write ),
            .expected = f.inside( symbolic, address, 4 ),
        } );

        auto sized = f.memory.symbolize(
            f.memory.fork( f.state ), address, symbolic );

        f.check_partition( sized );
        f.check_equivalent( {
            .actual = f.success_guard( sized ),
            .expected = ule( symbolic, f.pointer( 4 ) ),
        } );

        const auto unsupported_step = f.memory.symbolize(
            std::move( f.state ), address, boolean );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_2 = f.memory.symbolize(
            std::move( f.state ), boolean, f.pointer( 0 ) );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_3 = f.memory.symbolize(
            std::move( f.state ), f.ctx.bv_val( 0, bits + 8 ), f.pointer( 0 ) );

        f.check_incomplete( {
            .step = unsupported_step_3,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.symbolize( std::move( f.state ),
                Expr{}, f.pointer( 0 ) ) );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto foreign = other.terms().bv_val( 0, bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.symbolize( std::move( f.state ), address, foreign ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolize_extent_is_not_truncated )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        MemoryFixture::accept( f.state, f.memory.symbolize(
            std::move( f.state ), address, f.ctx.bv_val( 4, 128 ) ) );

        const auto old = f.load( address, 4 );
        const auto huge = bv_power_of_two( f.ctx, 64, 128 );

        const auto out_of_bounds_step = f.memory.symbolize(
            std::move( f.state ), address, huge );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = old,
        } );
    } );
}

SYMSALA_TEST( symbolize_last_address_does_not_wrap )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto last = f.pointer( f.memory.layout().max() );
        f.symbolize( last, 1 );
        const auto byte = f.load( last, 1 );

        SYMSALA_CHECK( !byte.is_numeral() );

        const auto out_of_bounds_step = f.memory.symbolize(
            std::move( f.state ), last, f.pointer( 2 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( last, 1 ),
            .expected = byte,
        } );
    } );
}

SYMSALA_TEST( symbolize_is_path_local )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        auto child = f.memory.fork( f.state );

        MemoryFixture::accept( child, f.memory.symbolize(
            std::move( child ), address, f.pointer( 4 ) ) );
        const auto child_value = MemoryFixture::accept( child,
            f.memory.load( std::move( child ), address, f.load_spec( 4 ) ) );

        check_can_differ( f, child_value, f.ctx.bv_val( 0, 32 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolize_copy_preserves_symbolized_values_after_overwrite )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto src = f.allocate( 4 );
        const auto dst = f.allocate( 4 );

        f.symbolize( src, 4 );

        const auto old = f.load( src, 4 );
        f.copy( dst, src, 4 );
        f.fill( src, f.ctx.bv_val( 0, 8 ), 4 );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( dst, 4 ),
            .expected = old,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( src, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolize_memoryaccess_symbolize_is_atomic_on_failure )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        EvaluatorFixture f( { 4 }, {}, bits );

        f.set_local( 0, 17 );
        const auto address = f.local( 0 );

        f.memory->symbolize( *f.state, address, f.value( 4, bits ) );
        const auto old = f.memory->load( *f.state, address, 4 );

        SYMSALA_CHECK( !old.is_numeral() );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory->symbolize( *f.state, address, f.value( 5, bits ) ) );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.memory->load( *f.state, address, 4 ),
            .expected = old,
        } );
    } );
}

} // namespace sala::sym::test
