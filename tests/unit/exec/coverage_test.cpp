#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/executor.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( error_call_coverage_direct_target_call_is_coverage_not_error )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        const auto target = f.function( "reach_error" );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( target, 0, Opcode::__INVALID__ );
        f.cover_error_call();

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Covered,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().status(),
            .expected = exec::State::Status::Covered,
        } );
        SYMSALA_CHECK( !f.state().terminal );
        const auto &hit = f.executor->analysis().coverage_hit();

        SYMSALA_CHECK( hit );
        SYMSALA_CHECK_EQUAL( {
            .actual = hit->target,
            .expected = target,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = hit->location.func,
            .expected = main,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = hit->location.instr,
            .expected = 0u,
        } );

        // Re-running resets coverage and does not retain a stale hit.
        f.cover_error_call( "other" );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Incomplete,
        } );
        SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->analysis().result(),
            .expected = AnalysisResult::Incomplete,
        } );
    } );
}

SYMSALA_TEST( error_call_coverage_custom_target_name )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        const auto target = f.function( "fail_here" );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.cover_error_call( "fail_here" );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Covered,
        } );
    } );
}

SYMSALA_TEST( error_call_coverage_halt_is_not_coverage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::HALT );
        f.cover_error_call();

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
        SYMSALA_CHECK( f.state().terminal );
    } );
}

SYMSALA_TEST( error_call_coverage_unreached_target_is_not_coverage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.function( "reach_error" );
        f.emit( main, 0, Opcode::RET );
        f.cover_error_call();

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
    } );
}

SYMSALA_TEST( error_call_coverage_entry_mismatch_is_rejected )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "other" );
        f.emit( main, 0, Opcode::RET );
        f.cover_error_call();

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );
    } );
}

SYMSALA_TEST( error_call_coverage_initializer_can_relocate_constant_pointers )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto init = f.function( sala::Program::static_initializer_name() );
        const auto main = f.function( "main", { 4 } );
        f.program.set_entry_function( main );
        const auto pointer = f.constant( 0, pointer_bytes( bits ) );
        const auto value = f.constant( 42, 4 );

        f.emit( init, 0, Opcode::ADDRESS, "cc", { pointer, value } );
        f.emit( init, 0, Opcode::RET );
        f.emit( main, 0, Opcode::LOAD, "lc", { 0, pointer } );
        const auto good = f.expect_equal( main, 0,
            { 0, Descriptor::LOCAL }, 42, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
    } );
}

SYMSALA_TEST( error_call_coverage_analysis_owns_a_snapshot_of_the_request_and_result )
{
    ExecutorFixture f;

    const auto main = f.function();
    const auto target = f.function( "reach_error" );

    f.emit( target, 0, Opcode::__INVALID__ );
    f.emit( main, 0, Opcode::CALL, "f", { target } );
    f.cover_error_call();
    f.executor = make_ptr< exec::Executor >( Program( f.program ), f.config );
    exec::Executor independent( Program( f.program ), f.config );

    const auto &analysis = f.executor->analysis();

    SYMSALA_CHECK( !analysis.has_result() );
    SYMSALA_CHECK( !analysis.coverage_hit() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        analysis.result() );

    const auto run_result = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result,
        .expected = AnalysisResult::Covered,
    } );
    SYMSALA_CHECK( analysis.has_result() );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.result(),
        .expected = AnalysisResult::Covered,
    } );
    SYMSALA_CHECK( analysis.coverage_hit() );
    SYMSALA_CHECK( !independent.analysis().has_result() );
    SYMSALA_CHECK( !independent.analysis().coverage_hit() );

    f.cover_error_call( "other" );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.request().coverage().target,
        .expected = "reach_error",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.result(),
        .expected = AnalysisResult::Covered,
    } );

    const auto run_result_2 = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result_2,
        .expected = AnalysisResult::Incomplete,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.request().coverage().target,
        .expected = "other",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.result(),
        .expected = AnalysisResult::Incomplete,
    } );
    SYMSALA_CHECK( !analysis.coverage_hit() );

    f.config.analysis = Coverage{ Coverage::Kind::Branches, {} };
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
        f.run() );
    SYMSALA_CHECK( !analysis.has_result() );
    SYMSALA_CHECK( !analysis.coverage_hit() );
}

SYMSALA_TEST( error_call_coverage_confirmed_hit_remains_covered_when_analysis_finishes )
{
    Analysis analysis( Coverage{ Coverage::Kind::ErrorCall, "reach_error" } );
    analysis.cover( CoverageHit{ 1, 2, { 3, 4, 5 } } );
    analysis.finish( AnalysisResult::Incomplete );

    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.result(),
        .expected = AnalysisResult::Covered,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.coverage_hit()->state,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.coverage_hit()->target,
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = analysis.coverage_hit()->location.instr,
        .expected = 5u,
    } );

    analysis.reset( Verification{} );
    SYMSALA_CHECK( !analysis.has_result() );
    SYMSALA_CHECK( !analysis.coverage_hit() );
    SYMSALA_CHECK( !analysis.covers_call( "reach_error" ) );
}

SYMSALA_TEST( error_call_coverage_initialization_failure_records_incomplete_analysis )
{
    ExecutorFixture f;

    const auto main = f.function( "main", {}, { 2 } );
    f.emit( main, 0, Opcode::RET );

    const auto run_result = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result,
        .expected = exec::RunResult::Incomplete,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.executor->analysis().result(),
        .expected = AnalysisResult::Incomplete,
    } );
    SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
}

SYMSALA_TEST( error_call_coverage_unsupported_analysis_is_not_silently_ignored )
{
    ExecutorFixture f;

    const auto main = f.function();
    f.emit( main, 0, Opcode::RET );

    f.config.analysis = Verification{ { Property::Kind::NoOverflow, {} } };
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported, f.run() );

    f.config.analysis = Coverage{ Coverage::Kind::Branches, {} };
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported, f.run() );

    f.config.analysis = Verification{};

    const auto run_result = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result,
        .expected = exec::RunResult::Exhausted,
    } );
}

SYMSALA_TEST( error_call_coverage_confirmed_coverage_wins_over_incomplete_paths )
{
    ExecStatistics _stats;
    exec::StateManager states( _stats );
    states.set_status( states.create( mem::State{} ), exec::State::Status::Incomplete );
    states.set_status( states.create( mem::State{} ), exec::State::Status::Covered );

    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Covered,
    } );
}

} // namespace sala::sym::test
