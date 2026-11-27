#include "framework.hpp"
#include "fixture/symbolic_bulk.hpp"
#include "exec/fixture/allocation.hpp"
#include "exec/fixture/branch.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( fixture_pointer_width_values_match_the_target_layout )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto first = f.symbolic_pointer( "address" );
        const auto second = f.symbolic_pointer( "address" );
        auto solver = solver_with_path( f.solvers, {} );
        solver.add( first != second );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.pointer_bytes(),
            .expected = bits / 8,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.width(),
            .expected = bits,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
    } );
}

SYMSALA_TEST( fixture_wide_powers_of_two_are_exact_and_reject_invalid_bits )
{
    MemoryFixture f( 64 );

    const auto actual = bv_power_of_two( f.ctx, 64, 128 );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = actual,
        .expected = sala::sym::concat( f.ctx.bv_one( 64 ), f.ctx.bv_zero( 64 ) ),
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = bv_power_of_two( f.ctx, 0, 8 ),
        .expected = f.ctx.bv_one( 8 ),
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = bv_power_of_two( f.ctx, 127, 128 ).extract( 127, 127 ),
        .expected = f.ctx.bv_one( 1 ),
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        bv_power_of_two( f.ctx, 128, 128 ) );
}

SYMSALA_TEST( fixture_solver_paths_are_replayed_without_leaking_to_other_solvers )
{
    SymbolicBulkFixture f( 64 );

    const auto address = f.address();
    f.path.push_back( address == f.pointer( 7 ) );
    auto constrained = solver_with_path( f.solvers, f.path );
    auto independent = solver_with_path( f.solvers, {} );

    constrained.add( address != f.pointer( 7 ) );
    independent.add( address != f.pointer( 7 ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = constrained.check(),
        .expected = smt::SolverStatus::UNSAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = independent.check(),
        .expected = smt::SolverStatus::SAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.size(),
        .expected = 1u,
    } );
}

SYMSALA_TEST( fixture_byte_checks_use_the_path_and_check_both_components )
{
    SymbolicBulkFixture f( 64 );

    const auto enabled = f.ctx.fresh( "enabled", f.ctx.bool_sort() );
    const mem::StorageByte actual{ ite( enabled,
        f.ctx.bv_val( 42, 8 ), f.ctx.bv_val( 99, 8 ) ), enabled };
    f.path.push_back( enabled );

    f.check_byte( {
        .actual = actual,
        .expected = f.byte( 42 ),
    } );

    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        test::check_byte( f.solvers, {
            .actual = actual,
            .expected = f.byte( 42 ),
        } ) );
    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        f.check_byte( {
            .actual = actual,
            .expected = f.byte( 17 ),
        } ) );
    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        f.check_byte( {
            .actual = actual,
            .expected = f.byte( 42, false ),
        } ) );
}

SYMSALA_TEST( fixture_inspections_preserve_constness_and_copy_on_write_isolation )
{
    MemoryFixture f( 64 );

    auto child = f.memory.fork( f.state );
    const auto &parent = std::as_const( f.state );
    const auto *original = &f.data( parent );

    f.storage( child ).write( 0, u8( 7 ) );

    SYMSALA_CHECK_TYPE( const mem::ByteStorage &, f.storage( parent ) );
    SYMSALA_CHECK_TYPE( mem::ByteStorage &, f.storage( child ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = &f.data( parent ),
        .expected = original,
    } );
    SYMSALA_CHECK( &f.data( std::as_const( child ) ) != original );
    SYMSALA_CHECK( f.storage( parent ).read( 0 ).initialized.is_false() );
    f.check_byte( {
        .actual = f.storage( std::as_const( child ) ).read( 0 ),
        .expected = f.byte( 7 ),
    } );
}

SYMSALA_TEST( fixture_pointer_slot_readers_use_the_supplied_state_and_target_width )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        AllocationFixture reader( bits );
        const auto slot = f.allocate( f.pointer_bytes() );
        const auto expected = u64( 0x01020304 );
        f.store( slot, f.pointer( expected ) );
        exec::State state( 0, f.memory.fork( f.state ) );
        exec::Frame frame;
        frame.locals.push_back( slot );
        state.frames.push_back( std::move( frame ) );
        state.statics.push_back( slot );

        const auto local = reader.local_pointer( state, 0 );
        const auto global = reader.static_pointer( state, 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = local,
            .expected = expected,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = global,
            .expected = expected,
        } );
    } );
}

SYMSALA_TEST( fixture_feasibility_distinguishes_unsatisfiable_paths_from_query_failures )
{
    for ( const auto satisfiable : { false, true } )
    {
        subtest( satisfiable ? "sat" : "unsat", [ = ]
        {
            BranchFixture f;

            f.state->path_cond.add( f.ctx.bool_val( satisfiable ) );
            const auto actual = f.feasible( *f.state );

            SYMSALA_CHECK_EQUAL( {
                .actual = actual,
                .expected = satisfiable,
            } );
        } );
    }
}

SYMSALA_TEST( fixture_feasibility_does_not_hide_solver_failures_as_infeasible )
{
    FaultBranchFixture f;

    f.faults.stage = QueryStage::Check;
    f.faults.kind = exec::QueryFailureKind::Failure;

    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        test::feasible( f.queries, *f.state ) );
}

} // namespace sala::sym::test
