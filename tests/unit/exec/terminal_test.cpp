#include "framework.hpp"
#include "fixture/executor.hpp"
#include "mem/storage.hpp"

#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( terminal_results )
{
    using Status = exec::State::Status;

    subtest( "incomplete_paths_win_over_other_terminal_states", []
    {
        exec::StateManager states;
        for ( const auto status : { Status::Completed, Status::Error, Status::Infeasible } )
            states.create( mem::State{} ).status = status;
        SYMSALA_CHECK_EQUAL( exec::result( states ), exec::RunResult::Exhausted );

        states.create( mem::State{} ).status = Status::Incomplete;
        states.create( mem::State{} ).status = Status::Completed;
        SYMSALA_CHECK_EQUAL( exec::result( states ), exec::RunResult::Incomplete );

        states.reset();
        states.create( mem::State{} ).status = Status::Incomplete;
        states.create( mem::State{} ).status = Status::Error;
        SYMSALA_CHECK_EQUAL( exec::result( states ), exec::RunResult::Incomplete );
    } );

    subtest( "an_unprocessed_running_state_is_not_exhausted", []
    {
        exec::StateManager states;
        SYMSALA_CHECK_EQUAL( exec::result( states ), exec::RunResult::Exhausted );

        auto &state = states.create( mem::State{} );
        SYMSALA_CHECK_EQUAL( state.status, Status::Running );
        SYMSALA_CHECK( !state.terminal );
        SYMSALA_CHECK_EQUAL( exec::result( states ), exec::RunResult::Incomplete );
    } );

    subtest( "terminal_states_cannot_be_forked", []
    {
        exec::StateManager states;
        auto &state = states.create( mem::State{} );

        for ( const auto status : { Status::Completed, Status::Error,
            Status::Incomplete, Status::Infeasible } )
        {
            state.status = status;
            SYMSALA_CHECK_THROWS_AS( states.fork( state ), exc::Error );
        }

        states.reset();
        auto &running = states.create( mem::State{} );
        auto &child = states.fork( running );

        SYMSALA_CHECK_EQUAL( running.id, 0u );
        SYMSALA_CHECK_EQUAL( child.status, Status::Running );
        SYMSALA_CHECK( !child.terminal );
    } );

    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "returned_root_is_completed_and_globals_remain_live", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 }, { bits / 8 } );
            f.constant( 42, 4 );
            f.global( 4 );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.completed();
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );

            const auto &allocator = mem::memory_data( f.state().mem ).allocator;
            for ( const auto &address : { f.state().constants[ 0 ], f.state().statics[ 0 ] } )
            {
                const auto *allocation = allocator.find( *address.numeral_u64() );
                SYMSALA_CHECK( allocation && allocation->live );
                SYMSALA_CHECK_EQUAL( allocation->duration, mem::StorageDuration::Global );
            }
        } );

        subtest( prefix + "halt_is_a_program_error_not_completion", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::HALT );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.state().status, Status::Error );
            SYMSALA_CHECK_EQUAL( f.failure< exec::ProgramError >().reason, "halt instruction" );
            SYMSALA_CHECK( f.state().terminal->guard.is_true() );
            SYMSALA_CHECK( f.state().terminal->location.has_value() );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, main );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 0u );
        } );

        subtest( prefix + "memory_fault_preserves_kind_guard_location_and_memory", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4, 4 } );
            f.emit( main, 0, Opcode::NOP );
            f.emit( main, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { 1, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::HALT );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );

            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK( !f.failure< mem::Fault >().reason.empty() );

            const auto &terminal = *f.state().terminal;
            SYMSALA_CHECK( terminal.guard.is_true() );
            SYMSALA_CHECK( terminal.location.has_value() );
            SYMSALA_CHECK_EQUAL( terminal.location->func, main );
            SYMSALA_CHECK_EQUAL( terminal.location->block, 0u );
            SYMSALA_CHECK_EQUAL( terminal.location->instr, 1u );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 1u );

            const auto destination = *f.state().frame().locals[ 0 ].numeral_u64();
            const auto &storage = mem::memory_data( f.state().mem ).storage;
            SYMSALA_CHECK( std::holds_alternative< std::monostate >(
                storage.read( destination ) ) );
            SYMSALA_CHECK( f.state().path_cond.constraints().empty() );
        } );

        subtest( prefix + "out_of_bounds_load_retains_the_fault_kind", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 8, bits / 8, 4 } );
            f.emit( main, 0, Opcode::ADDRESS,
                { { 1, Descriptor::LOCAL }, { 2, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::LOAD,
                { { 0, Descriptor::LOCAL }, { 1, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::OutOfBounds );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
        } );

        subtest( prefix + "invalid_free_does_not_retire_the_stack_target", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { bits / 8, 4 } );
            f.emit( main, 0, Opcode::ADDRESS,
                { { 0, Descriptor::LOCAL }, { 1, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::FREE, { { 0, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::InvalidFree );

            const auto address = *f.state().frame().locals[ 1 ].numeral_u64();
            const auto *allocation = mem::memory_data( f.state().mem ).allocator.find( address );
            SYMSALA_CHECK( allocation && allocation->live );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
        } );

        subtest( prefix + "unsupported_instruction_retains_an_incomplete_state", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::NOP );
            f.emit( main, 0, Opcode::__INVALID__ );
            f.emit( main, 0, Opcode::HALT );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            SYMSALA_CHECK( !f.failure< mem::Incomplete >().reason.empty() );
            SYMSALA_CHECK( f.state().terminal->guard.is_true() );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 1u );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 1u );
        } );

        subtest( prefix + "unsupported_arithmetic_stops_before_advancing", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 } );
            const auto one = f.constant( 1, 4 );
            const auto zero = f.constant( 0, 4 );
            f.emit( main, 0, Opcode::DIV, { { 0, Descriptor::LOCAL },
                { one, Descriptor::CONSTANT }, { zero, Descriptor::CONSTANT } },
                Modifier::UNSIGNED );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.instr, 0u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
        } );

        subtest( prefix + "unsupported_call_does_not_enter_the_callee", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            const auto callee = f.function( "callee" );
            f.emit( main, 0, Opcode::CALL, { { callee, Descriptor::FUNCTION } } );
            f.emit( main, 0, Opcode::RET );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.func, main );
        } );

        subtest( prefix + "startup_resource_failure_has_no_instruction_location", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.constant( 42, 4 );
            f.global( bits == 32 ? std::numeric_limits< u32 >::max()
                : std::numeric_limits< u64 >::max() );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete( mem::IncompleteReason::ResourceLimit );
            SYMSALA_CHECK( !f.state().terminal->location );
            SYMSALA_CHECK( f.state().terminal->guard.is_true() );
            SYMSALA_CHECK( f.state().frames.empty() );
            SYMSALA_CHECK_EQUAL( f.state().constants.size(), 1u );
            SYMSALA_CHECK( f.state().statics.empty() );
        } );

        subtest( prefix + "reset_discards_incomplete_status_and_reason", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::__INVALID__ );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            const auto reason = f.failure< mem::Incomplete >().reason;
            f.program.function_ref( main ).basic_block_ref( 0 )
                .instruction_ref( 0 ).set_opcode( Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
            SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().id, 0u );
            SYMSALA_CHECK( !reason.empty() );
        } );

        subtest( prefix + "startup_failure_can_be_fixed_before_the_next_run", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            auto &parameter = f.program.function_ref( main ).push_back_parameter();
            parameter.set_num_bytes( 2 );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            SYMSALA_CHECK( !f.state().terminal->location );

            parameter.set_num_bytes( bits / 8 );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );

        subtest( prefix + "initializer_fault_prevents_entry_execution", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( Program::static_initializer_name(), { 4, 4 } );
            const auto main = f.function();
            f.program.set_entry_function( main );
            f.emit( init, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { 1, Descriptor::LOCAL } } );
            f.emit( init, 0, Opcode::RET );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, init );
            SYMSALA_CHECK_EQUAL( f.state().frame().loc.func, init );
        } );

        subtest( prefix + "initializer_incompleteness_is_not_hidden_by_entry_return", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( Program::static_initializer_name() );
            const auto main = f.function();
            f.program.set_entry_function( main );
            f.emit( init, 0, Opcode::__INVALID__ );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, init );
        } );

        subtest( prefix + "invariant_errors_are_not_mislabeled_as_program_faults", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::JUMP );
            f.program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( 99 );

            SYMSALA_CHECK_THROWS_AS( f.run(), exc::Error );
            SYMSALA_CHECK( !f.state().terminal );
        } );
    }
}

} // namespace sala::sym::test
