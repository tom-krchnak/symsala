#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/executor.hpp"
#include "mem/data.hpp"

#include <limits>

namespace sala::sym::test
{

SYMSALA_TEST( program_error_accessors )
{
    using Status = exec::State::Status;

    const exec::Terminal::Error error( exec::ProgramError{ "halt" } );

    SYMSALA_CHECK( error.is_program_error() );
    SYMSALA_CHECK( !error.is_fault() && !error.is_incomplete() );
    SYMSALA_CHECK_EQUAL( {
        .actual = error.program_error().reason,
        .expected = "halt",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &error.reason(),
        .expected = &error.program_error().reason,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        error.fault() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        error.incomplete() );
}

SYMSALA_TEST( memory_fault_accessors )
{
    using Status = exec::State::Status;

    for ( const auto &error : {
        exec::Terminal::Error( mem::InvalidAccess( "bad pointer" ) ),
        exec::Terminal::Error( mem::Error( mem::InvalidAccess( "bad pointer" ) ) ) } )
    {
        SYMSALA_CHECK( error.is_fault() );
        SYMSALA_CHECK( !error.is_program_error() && !error.is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.fault().kind,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = error.reason(),
            .expected = "bad pointer",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &error.reason(),
            .expected = &error.fault().reason,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            error.program_error() );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            error.incomplete() );
    }
}

SYMSALA_TEST( incomplete_accessors )
{
    using Status = exec::State::Status;

    for ( const auto &error : {
        exec::Terminal::Error( mem::ResourceLimit( "capacity" ) ),
        exec::Terminal::Error( mem::Error( mem::ResourceLimit( "capacity" ) ) ) } )
    {
        auto copy = error;
        const auto moved = std::move( copy );

        SYMSALA_CHECK( moved.is_incomplete() );
        SYMSALA_CHECK( !moved.is_program_error() && !moved.is_fault() );
        SYMSALA_CHECK_EQUAL( {
            .actual = moved.incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = moved.reason(),
            .expected = "capacity",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &moved.reason(),
            .expected = &moved.incomplete().reason,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            moved.program_error() );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            moved.fault() );
    }
}

SYMSALA_TEST( step_statistics )
{
    using Status = exec::State::Status;

    ExecutorFixture f;

    const auto main = f.function();
    f.emit( main, 0, Opcode::NOP );
    f.emit( main, 0, Opcode::RET );
    f.cover_error_call();

    for ( unsigned run = 0; run < 2; ++run )
    {
        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto &stats = f.executor->statistics();

        SYMSALA_CHECK_EQUAL( {
            .actual = stats.eval.instructions,
            .expected = statistics_count( 3 ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = stats.exec.max_pending_states,
            .expected = statistics_count( 1 ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = stats.exec.forks,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = stats.solver.queries,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = stats.solver.time_ns,
            .expected = 0u,
        } );
    }
}

SYMSALA_TEST( disabled_statistics )
{
    using Status = exec::State::Status;

    if constexpr ( Statistics::enabled )
        return;

    ExecStatistics _stats;
    exec::StateManager states( _stats );
    auto &parent = states.create( mem::State{} );
    auto &child = states.fork( parent );
    states.set_status( child, Status::Incomplete );
    states.set_status( parent, Status::Covered );

    SYMSALA_CHECK_EQUAL( {
        .actual = states.states().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.status(),
        .expected = Status::Incomplete,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Covered,
    } );
    const auto &stats = states.statistics();

    SYMSALA_CHECK_EQUAL( {
        .actual = stats.states,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.running,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.completed,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.covered,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.infeasible,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.errors,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.incomplete,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.forks,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.max_pending_states,
        .expected = 0u,
    } );

    states.reset();
    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Exhausted,
    } );
}

SYMSALA_TEST( state_statistics )
{
    using Status = exec::State::Status;

    if constexpr ( !Statistics::enabled )
        return;

    ExecStatistics _stats;
    exec::StateManager states( _stats );
    const auto &statistics = states.statistics();

    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.states,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.running,
        .expected = 0u,
    } );

    auto &parent = states.create( mem::State{} );

    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.states,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.running,
        .expected = 1u,
    } );

    for ( const auto status : { Status::Completed, Status::Covered,
        Status::Infeasible, Status::Error, Status::Incomplete } )
    {
        auto &child = states.fork( parent );

        SYMSALA_CHECK_EQUAL( {
            .actual = statistics.running,
            .expected = 2u,
        } );
        states.set_status( child, status );
        SYMSALA_CHECK_EQUAL( {
            .actual = statistics.running,
            .expected = 1u,
        } );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.forks,
        .expected = 5u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.states,
        .expected = 6u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.completed,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.covered,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.infeasible,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.errors,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.incomplete,
        .expected = 1u,
    } );

    states.set_status( parent, Status::Completed );
    states.set_status( parent, Status::Completed );

    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.running,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.completed,
        .expected = 2u,
    } );

    exec::State unmanaged( 0, mem::State{} );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        states.set_status( unmanaged, Status::Error ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.errors,
        .expected = 1u,
    } );

    states.reset();

    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.states,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.running,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.completed,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.covered,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.infeasible,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.errors,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.incomplete,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.forks,
        .expected = 0u,
    } );

    states.create( mem::State{} );

    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.states,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = statistics.running,
        .expected = 1u,
    } );
}

SYMSALA_TEST( incomplete_priority )
{
    using Status = exec::State::Status;

    ExecStatistics _stats;
    exec::StateManager states( _stats );
    for ( const auto status : { Status::Completed, Status::Aborted,
            Status::Error, Status::Infeasible } )
        states.set_status( states.create( mem::State{} ), status );

    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Exhausted,
    } );

    states.set_status( states.create( mem::State{} ), Status::Incomplete );
    states.set_status( states.create( mem::State{} ), Status::Completed );

    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Incomplete,
    } );

    states.reset();
    states.set_status( states.create( mem::State{} ), Status::Incomplete );
    states.set_status( states.create( mem::State{} ), Status::Error );

    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Incomplete,
    } );
}

SYMSALA_TEST( unprocessed_running_state )
{
    using Status = exec::State::Status;

    ExecStatistics _stats;
    exec::StateManager states( _stats );

    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Exhausted,
    } );

    auto &state = states.create( mem::State{} );

    SYMSALA_CHECK_EQUAL( {
        .actual = state.status(),
        .expected = Status::Running,
    } );
    SYMSALA_CHECK( !state.terminal );
    SYMSALA_CHECK_EQUAL( {
        .actual = exec::result( states ),
        .expected = exec::RunResult::Incomplete,
    } );
}

SYMSALA_TEST( terminal_fork )
{
    using Status = exec::State::Status;

    ExecStatistics _stats;
    exec::StateManager states( _stats );
    auto &state = states.create( mem::State{} );

    for ( const auto status : { Status::Completed, Status::Aborted,
        Status::Error, Status::Incomplete, Status::Infeasible } )
    {
        states.set_status( state, status );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            states.fork( state ) );
    }

    states.reset();
    auto &running = states.create( mem::State{} );
    auto &child = states.fork( running );

    SYMSALA_CHECK_EQUAL( {
        .actual = running.id,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.status(),
        .expected = Status::Running,
    } );
    SYMSALA_CHECK( !child.terminal );
}

SYMSALA_TEST( root_return )
{
    using Status = exec::State::Status;

    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4 }, { pointer_bytes( bits ) } );
        f.constant( 42, 4 );
        f.global( 4 );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 1u,
        } );

        const auto &allocator = f.allocator( f.state() );
        const std::array address_cases = { f.state().globals().constants[ 0 ],
            f.state().globals().statics[ 0 ] };

        for_subtests( combinations( address_cases ),
            [ & ]( const auto &address )
        {
            const auto allocation = allocator.find( *address.numeral_u64() );

            SYMSALA_CHECK( allocation && allocation->live );
            SYMSALA_CHECK_EQUAL( {
                .actual = allocation->duration,
                .expected = mem::StorageDuration::Global,
            } );
        } );
    } );
}

SYMSALA_TEST( halt_error )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::HALT );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().status(),
            .expected = Status::Error,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failure< exec::ProgramError >().reason,
            .expected = "halt instruction",
        } );
        SYMSALA_CHECK( f.state().terminal->guard.is_true() );
        SYMSALA_CHECK( f.state().terminal->location.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->func,
            .expected = main,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( terminal_state_reclamation_keeps_owned_diagnostics )
{
    ExecutorFixture f;
    const auto main = f.function( "main", { 4 } );
    f.emit( main, 0, Opcode::HALT );
    (void) f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = f.executor->find_live_state( 0 ),
        .expected = nullptr
    } );
    const auto &terminal = f.executor->summary().terminals.at( 0 );
    SYMSALA_CHECK_EQUAL( {
        .actual = terminal.status,
        .expected = exec::State::Status::Error
    } );
    SYMSALA_CHECK( terminal.location.has_value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = terminal.location->func,
        .expected = main
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = terminal.error.program_error().reason,
        .expected = "halt instruction"
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.failure< exec::ProgramError >().reason,
        .expected = "halt instruction"
    } );
}

SYMSALA_TEST( fault_details )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4, 4 } );
        f.emit( main, 0, Opcode::NOP );
        f.emit( main, 0, Opcode::COPY, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::HALT );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        f.check_fault( {
            .expected = mem::FaultKind::Uninitialized,
        } );
        SYMSALA_CHECK( !f.failure< mem::Fault >().reason.empty() );

        const auto &terminal = *f.state().terminal;

        SYMSALA_CHECK( terminal.guard.is_true() );
        SYMSALA_CHECK( terminal.location.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = terminal.location->func,
            .expected = main,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = terminal.location->block,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = terminal.location->instr,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 1u,
        } );

        const auto destination = *f.state().frame().locals()[ 0 ].numeral_u64();
        const auto &storage = f.storage( f.state() );

        SYMSALA_CHECK( storage.read( destination ).initialized.is_false() );
        SYMSALA_CHECK( f.state().path_cond.constraints().empty() );
    } );
}

SYMSALA_TEST( load_bounds )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 8, pointer_bytes( bits ), 4 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 2 } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::OutOfBounds,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( invalid_free )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { pointer_bytes( bits ), 4 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::FREE, "l", { 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::InvalidFree,
        } );

        const auto address = *f.state().frame().locals()[ 1 ].numeral_u64();
        const auto allocation = f.allocator( f.state() ).find( address );

        SYMSALA_CHECK( allocation && allocation->live );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( unsupported_instruction )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::NOP );
        f.emit( main, 0, Opcode::__INVALID__ );
        f.emit( main, 0, Opcode::HALT );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK( !f.failure< mem::Incomplete >().reason.empty() );
        SYMSALA_CHECK( f.state().terminal->guard.is_true() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( unsupported_arithmetic )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4 } );
        const auto one = f.constant( 1, 4 );
        const auto zero = f.constant( 0, 4 );

        f.emit( main, 0, Opcode::DIV, "lcc", { 0, one, zero }, "u" );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( unsupported_call )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        const auto callee = f.function( "callee" );
        f.program.function_ref( callee ).set_external( true );

        f.emit( main, 0, Opcode::CALL, "f", { callee } );
        f.emit( main, 0, Opcode::RET );
        f.emit( callee, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frames.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.func,
            .expected = main,
        } );
    } );
}

SYMSALA_TEST( startup_resource_failure )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.constant( 42, 4 );
        f.global( f.config.layout.max() );
        f.emit( main, 0, Opcode::RET );

        SYMSALA_CHECK_THROWS_AS( exc::ExecError, f.run() );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
        SYMSALA_CHECK( !f.state().terminal->location );
        SYMSALA_CHECK( f.state().terminal->guard.is_true() );
        SYMSALA_CHECK( f.state().frames.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().globals().constants.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.state().globals().statics.empty() );
    } );
}

SYMSALA_TEST( reset_incomplete )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::__INVALID__ );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        const auto reason = f.failure< mem::Incomplete >().reason;
        f.program.function_ref( main ).basic_block_ref( 0 )
            .instruction_ref( 0 ).set_opcode( Opcode::RET );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );

        f.executor.reset();
        const auto run_result_3 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_3,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().id,
            .expected = 0u,
        } );
        SYMSALA_CHECK( !reason.empty() );
    } );
}

SYMSALA_TEST( startup_retry )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        auto &parameter = f.program.function_ref( main ).push_back_parameter();
        parameter.set_num_bytes( 2 );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK( !f.state().terminal->location );

        parameter.set_num_bytes( pointer_bytes( bits ) );
        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Incomplete,
        } );

        f.executor.reset();
        const auto run_result_3 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_3,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
    } );
}

SYMSALA_TEST( initializer_fault )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto initializer_name = sala::Program::static_initializer_name();
        const auto init = f.function( initializer_name, { 4, 4 } );
        const auto main = f.function();
        f.program.set_entry_function( main );
        f.emit( init, 0, Opcode::COPY, "ll", { 0, 1 } );
        f.emit( init, 0, Opcode::RET );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::Uninitialized,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->func,
            .expected = init,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.func,
            .expected = init,
        } );
    } );
}

SYMSALA_TEST( incomplete_initializer )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto init = f.function( sala::Program::static_initializer_name() );
        const auto main = f.function();
        f.program.set_entry_function( main );

        f.emit( init, 0, Opcode::__INVALID__ );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().terminal->location->func,
            .expected = init,
        } );
    } );
}

SYMSALA_TEST( invariant_errors )
{
    using Status = exec::State::Status;

    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::JUMP );
        f.program.function_ref( main ).basic_block_ref( 0 )
            .push_back_successor( 99 );

        SYMSALA_CHECK_THROWS_AS( exc::Error, f.run() );
        SYMSALA_CHECK( !f.state().terminal );
    } );
}

} // namespace sala::sym::test
