#include "framework.hpp"
#include "fixture/executor.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( error_call_coverage )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "direct_target_call_is_coverage_not_error", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            const auto target = f.function( "reach_error" );
            f.emit( main, 0, Opcode::CALL, { { target, Descriptor::FUNCTION } } );
            f.emit( target, 0, Opcode::__INVALID__ );
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Covered );
            SYMSALA_CHECK_EQUAL( f.state().status(), exec::State::Status::Covered );
            SYMSALA_CHECK( !f.state().terminal );
            const auto &hit = f.executor->analysis().coverage_hit();
            SYMSALA_CHECK( hit );
            SYMSALA_CHECK_EQUAL( hit->target, target );
            SYMSALA_CHECK_EQUAL( hit->location.func, main );
            SYMSALA_CHECK_EQUAL( hit->location.instr, 0u );

            // Re-running resets coverage and does not retain a stale hit.
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "other" };
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
            SYMSALA_CHECK_EQUAL( f.executor->analysis().result(), AnalysisResult::Incomplete );
        } );

        subtest( prefix + "custom_target_name", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            const auto target = f.function( "fail_here" );
            f.emit( main, 0, Opcode::CALL, { { target, Descriptor::FUNCTION } } );
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "fail_here" };
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Covered );
        } );

        subtest( prefix + "halt_is_not_coverage", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::HALT );
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
            SYMSALA_CHECK( f.state().terminal );
        } );

        subtest( prefix + "unreached_target_is_not_coverage", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.function( "reach_error" );
            f.emit( main, 0, Opcode::RET );
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
        } );

        subtest( prefix + "entry_mismatch_is_rejected", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "other" );
            f.emit( main, 0, Opcode::RET );
            f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
            SYMSALA_CHECK_THROWS_AS( f.run(), exc::Error );
        } );

        subtest( prefix + "initializer_can_relocate_constant_pointers", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( sala::Program::static_initializer_name() );
            const auto main = f.function( "main", { 4 } );
            f.program.set_entry_function( main );
            const auto pointer = f.constant( 0, bits / 8 );
            const auto value = f.constant( 42, 4 );
            f.emit( init, 0, Opcode::ADDRESS, {
                { pointer, Descriptor::CONSTANT }, { value, Descriptor::CONSTANT } } );
            f.emit( init, 0, Opcode::RET );
            f.emit( main, 0, Opcode::LOAD, {
                { 0, Descriptor::LOCAL }, { pointer, Descriptor::CONSTANT } } );
            const auto good = f.expect_equal( main, 0,
                { 0, Descriptor::LOCAL }, 42, 4 );
            f.emit( main, good, Opcode::RET );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );
    }

    subtest( "analysis_owns_a_snapshot_of_the_request_and_result", []
    {
        ExecutorFixture f;
        const auto main = f.function();
        const auto target = f.function( "reach_error" );
        f.emit( target, 0, Opcode::__INVALID__ );
        f.emit( main, 0, Opcode::CALL, { { target, Descriptor::FUNCTION } } );
        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
        f.executor = make_ptr< exec::Executor >( Program( f.program ), f.config );
        exec::Executor independent( Program( f.program ), f.config );

        const auto &analysis = f.executor->analysis();
        SYMSALA_CHECK( !analysis.has_result() );
        SYMSALA_CHECK( !analysis.coverage_hit() );
        SYMSALA_CHECK_THROWS_AS( analysis.result(), exc::Error );

        SYMSALA_CHECK_EQUAL( f.run(), AnalysisResult::Covered );
        SYMSALA_CHECK( analysis.has_result() );
        SYMSALA_CHECK_EQUAL( analysis.result(), AnalysisResult::Covered );
        SYMSALA_CHECK( analysis.coverage_hit() );
        SYMSALA_CHECK( !independent.analysis().has_result() );
        SYMSALA_CHECK( !independent.analysis().coverage_hit() );

        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "other" };
        SYMSALA_CHECK_EQUAL( analysis.request().coverage().target, "reach_error" );
        SYMSALA_CHECK_EQUAL( analysis.result(), AnalysisResult::Covered );

        SYMSALA_CHECK_EQUAL( f.run(), AnalysisResult::Incomplete );
        SYMSALA_CHECK_EQUAL( analysis.request().coverage().target, "other" );
        SYMSALA_CHECK_EQUAL( analysis.result(), AnalysisResult::Incomplete );
        SYMSALA_CHECK( !analysis.coverage_hit() );

        f.config.analysis = Coverage{ Coverage::Kind::Branches, {} };
        SYMSALA_CHECK_THROWS_AS( f.run(), exc::Unsupported );
        SYMSALA_CHECK( !analysis.has_result() );
        SYMSALA_CHECK( !analysis.coverage_hit() );
    } );

    subtest( "confirmed_hit_remains_covered_when_analysis_finishes", []
    {
        Analysis analysis( Coverage{ Coverage::Kind::ErrorCall, "reach_error" } );
        analysis.cover( CoverageHit{ 1, 2, { 3, 4, 5 } } );
        analysis.finish( AnalysisResult::Incomplete );

        SYMSALA_CHECK_EQUAL( analysis.result(), AnalysisResult::Covered );
        SYMSALA_CHECK_EQUAL( analysis.coverage_hit()->state, 1u );
        SYMSALA_CHECK_EQUAL( analysis.coverage_hit()->target, 2u );
        SYMSALA_CHECK_EQUAL( analysis.coverage_hit()->location.instr, 5u );

        analysis.reset( Verification{} );
        SYMSALA_CHECK( !analysis.has_result() );
        SYMSALA_CHECK( !analysis.coverage_hit() );
        SYMSALA_CHECK( !analysis.covers_call( "reach_error" ) );
    } );

    subtest( "initialization_failure_records_incomplete_analysis", []
    {
        ExecutorFixture f;
        const auto main = f.function( "main", {}, { 2 } );
        f.emit( main, 0, Opcode::RET );

        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
        SYMSALA_CHECK_EQUAL( f.executor->analysis().result(), AnalysisResult::Incomplete );
        SYMSALA_CHECK( !f.executor->analysis().coverage_hit() );
    } );

    subtest( "unsupported_analysis_is_not_silently_ignored", []
    {
        ExecutorFixture f;
        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );

        f.config.analysis = Verification{ { Property::Kind::NoOverflow, {} } };
        SYMSALA_CHECK_THROWS_AS( f.run(), exc::Unsupported );

        f.config.analysis = Coverage{ Coverage::Kind::Branches, {} };
        SYMSALA_CHECK_THROWS_AS( f.run(), exc::Unsupported );

        f.config.analysis = Verification{};
        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
    } );

    subtest( "confirmed_coverage_wins_over_incomplete_paths", []
    {
        ExecStatistics _stats;
        exec::StateManager states( _stats );
        states.set_status( states.create( mem::State{} ), exec::State::Status::Incomplete );
        states.set_status( states.create( mem::State{} ), exec::State::Status::Covered );
        SYMSALA_CHECK_EQUAL( exec::result( states ), exec::RunResult::Covered );
    } );
}

} // namespace sala::sym::test
