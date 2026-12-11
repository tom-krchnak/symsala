#include "fixture/combinations.hpp"
#include "expr/fixture/division_seed.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( division_seed_rejects_wide_fanout_before_enqueuing_children )
{
    const std::array fanouts = { 64u, 379u, 380u, 384u, 4096u };

    for_subtests( combinations( pointer_widths, fanouts ),
        [ & ]( const u32 bits, const u32 fanout )
    {
        DivisionSeedFixture f( bits );
        const auto term = f.wide( fanout );
        SYMSALA_CHECK_EQUAL( {
            .actual = term.num_args(),
            .expected = fanout
        } );
        // The root and the shared equality/division add five jobs to the fanout.
        f.check_seed( f.assertions( term ), fanout <= 379 );
    } );
}

SYMSALA_TEST( division_seed_bounds_total_work_on_shared_dags )
{
    const std::array depths = { 0u, 8u, 174u, 175u, 189u, 190u, 256u };
    const std::array root_counts = { 1u, 32u };

    for_subtests( combinations( pointer_widths, depths, root_counts ),
        [ & ]( const u32 bits, const u32 depth, const u32 roots )
    {
        DivisionSeedFixture f( bits );
        // Duplicate roots and edges consume work even when their ASTs are shared.
        const auto work = roots + 2 * depth + 4;
        f.check_seed( f.assertions( f.shared_chain( depth ), roots ), work <= 384 );
    } );
}

SYMSALA_TEST( division_seed_skips_wide_queries_without_signed_division )
{
    const std::array fanouts = { 64u, 384u, 4096u };

    for_subtests( combinations( pointer_widths, fanouts ),
        [ & ]( const u32 bits, const u32 fanout )
    {
        DivisionSeedFixture f( bits );
        const auto term = f.wide( fanout, false );
        SYMSALA_CHECK_EQUAL( {
            .actual = term.num_args(),
            .expected = fanout
        } );

        f.check_seed( f.assertions( term ), false );
    } );
}

SYMSALA_TEST( division_seed_preserves_variable_and_assertion_limits )
{
    const std::array counts = { 0u, 1u, 64u, 65u };
    for_subtests( combinations( pointer_widths, counts ),
        [ & ]( const u32 bits, const u32 count )
    {
        DivisionSeedFixture f( bits );
        f.check_seed( f.assertions( f.many_variables( count ) ),
            count != 0 && count <= 64 );
    } );

    const std::array roots = { 0u, 1u, 32u, 33u };
    for_subtests( combinations( pointer_widths, roots ),
        [ & ]( const u32 bits, const u32 count )
    {
        DivisionSeedFixture f( bits );
        f.check_seed( f.assertions( f.condition(), count ),
            count != 0 && count <= 32 );
    } );
}

SYMSALA_TEST( division_seed_keeps_existing_rejection_guards )
{
    DivisionSeedFixture f( 32 );
    f.check_seed( f.assertions( f.condition( false ) ), false );
    f.check_seed( f.assertions( z3::udiv( f.x, f.ctx.bv_val( 1, 32 ) ) == f.x ), false );
    f.check_seed( f.assertions( !f.condition() ), false );
    f.check_seed( f.assertions( f.condition() && f.ctx.bool_const( "flag" ) ), false );

    const auto integer = f.ctx.int_const( "integer" );
    f.check_seed( f.assertions( f.condition() && integer == 0 ), false );
    f.check_seed( f.assertions( z3::forall( f.x, f.condition() ) ), false );

    DivisionSeedFixture wide( 65 );
    wide.check_seed( wide.assertions( wide.condition() ), false );
}

SYMSALA_TEST( division_seed_exhaustion_preserves_solver_fallback_and_models )
{
    const std::array divisions = { false, true };
    const std::array assumptions = { false, true };
    const std::array satisfiable = { false, true };

    for_subtests( combinations( pointer_widths, divisions, assumptions, satisfiable ),
        [ & ]( const u32 bits, const bool division, const bool assuming, const bool sat )
    {
        DivisionSeedFixture f( bits );
        const auto formula = f.wide( 512, division );
        const auto two = f.x == f.ctx.bv_val( 2, bits );
        const auto query = f.x == f.ctx.bv_val( sat ? 2 : 3, bits );
        smt::Z3_Solver solver( f.ctx );
        solver.add( smt::handle( formula ) );
        solver.add( smt::handle( two ) );
        if ( !assuming )
            solver.add( smt::handle( query ) );

        const auto result = assuming
            ? solver.check_assuming( smt::handle( query ) ) : solver.check();
        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = sat ? smt::SolverStatus::SAT : smt::SolverStatus::UNSAT
        } );

        if ( sat )
        {
            const auto model = solver.model();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.evaluate( *model, f.x ).get_numeral_uint64(),
                .expected = 2u
            } );
            SYMSALA_CHECK( f.evaluate( *model, formula ).simplify().is_true() );
            SYMSALA_CHECK( f.evaluate( *model, query ).simplify().is_true() );
        }
    } );
}

SYMSALA_TEST( division_seed_fallback_does_not_reuse_a_stale_seed )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        DivisionSeedFixture f( bits );
        smt::Z3_Solver solver( f.ctx );
        const auto small = f.condition();

        solver.add( smt::handle( small ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT
        } );

        const auto first = solver.model();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.evaluate( *first, f.x ).get_numeral_uint64(),
            .expected = 0u
        } );

        const auto assumption = f.wide( 512 ) && f.x == f.ctx.bv_val( 2, bits );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check_assuming( smt::handle( assumption ) ),
            .expected = smt::SolverStatus::SAT
        } );

        const auto fallback = solver.model();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.evaluate( *fallback, f.x ).get_numeral_uint64(),
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.evaluate( *first, f.x ).get_numeral_uint64(),
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT
        } );

        const auto unassumed = solver.model();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.evaluate( *unassumed, f.x ).get_numeral_uint64(),
            .expected = 0u
        } );
    } );
}

} // namespace sala::sym::test
