#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/executor.hpp"

#include <utility>

namespace sala::sym::test
{

SYMSALA_TEST( executor_startup_instruction_modifier_strings )
{
    ExecutorFixture f;

    const auto main = f.function();

    for ( const auto [ text, expected ] : {
        std::pair{ "", Modifier::NONE },
        std::pair{ "s", Modifier::SIGNED },
        std::pair{ "u", Modifier::UNSIGNED },
        std::pair{ "f", Modifier::FLOATING },
        std::pair{ "w", Modifier::FLOATING_UNORDERED } } )
    {
        const auto &instr = f.emit( main, 0, Opcode::NOP, "", {}, text );

        SYMSALA_CHECK_EQUAL( {
            .actual = instr.modifier(),
            .expected = expected,
        } );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = f.emit( main, 0, Opcode::NOP ).modifier(),
        .expected = Modifier::NONE,
    } );

    for ( const auto invalid : { "n", "x", "ss" } )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.emit( main, 0, Opcode::NOP, "",
                {}, invalid ) );
    }
}

SYMSALA_TEST( executor_startup_empty_entry_runs_and_restarts )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_entry_index_is_not_assumed_to_be_zero )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto unused = f.function( "unused" );
        f.emit( unused, 0, Opcode::__INVALID__ );

        const auto main = f.function();
        f.program.set_entry_function( main );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_constants_locals_and_instruction_advancement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4 } );
        const auto seven = f.constant( 7, 4 );
        const auto three = f.constant( 3, 4 );

        f.emit( main, 0, Opcode::COPY, "lc", { 0, seven } );
        f.emit( main, 0, Opcode::ADD, "llc", { 0, 0, three }, "u" );

        const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 10, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_jump_starts_at_the_first_destination_instruction )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4 } );
        const auto target = f.block( main );
        const auto value = f.constant( 42, 4 );

        f.emit( main, 0, Opcode::NOP );
        f.emit( main, 0, Opcode::NOP );
        f.emit( main, 0, Opcode::JUMP );

        f.program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( target );
        f.emit( main, target, Opcode::COPY, "lc", { 0, value } );

        const auto good = f.expect_equal( main, target, { 0, Descriptor::LOCAL }, 42, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_initializer_runs_before_entry_and_preserves_statics )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto init = f.function( sala::Program::static_initializer_name() );
        const auto main = f.function( "main", { 4 } );

        f.program.set_entry_function( main );
        const auto global = f.global( 4 );
        const auto value = f.constant( 42, 4 );

        f.emit( init, 0, Opcode::COPY, "sc", { global, value } );
        f.emit( init, 0, Opcode::RET );
        f.emit( main, 0, Opcode::COPY, "ls", { 0, global } );

        const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 42, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_empty_initializer_transfers_to_entry )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_initializer_stack_is_retired_before_entry )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto pointer_bytes = f.pointer_bytes();
        const auto init = f.function( sala::Program::static_initializer_name(),
            { 4, pointer_bytes } );
        const auto main = f.function( "main", { pointer_bytes, 4 } );

        f.program.set_entry_function( main );
        const auto global = f.global( pointer_bytes );
        const auto value = f.constant( 42, 4 );

        f.emit( init, 0, Opcode::COPY, "lc", { 0, value } );
        f.emit( init, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( init, 0, Opcode::COPY, "sl", { global, 1 } );
        f.emit( init, 0, Opcode::RET );
        f.emit( main, 0, Opcode::COPY, "ls", { 0, global } );
        f.emit( main, 0, Opcode::LOAD, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
    } );
}

SYMSALA_TEST( executor_startup_entry_return_buffer_is_writable )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto pointer_bytes = f.pointer_bytes();
        const auto main = f.function( "main", { 4 }, { pointer_bytes } );
        const auto value = f.constant( 17, 4 );

        f.emit( main, 0, Opcode::STORE, "pc", { 0, value } );
        f.emit( main, 0, Opcode::LOAD, "lp", { 0, 0 } );
        const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 17, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_entry_arguments_are_created_after_initializer_teardown )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto pointer_bytes = f.pointer_bytes();
        const auto init = f.function( sala::Program::static_initializer_name(), { 4 } );
        const auto main = f.function( "main", { 4 }, { pointer_bytes } );

        f.program.set_entry_function( main );
        const auto value = f.constant( 17, 4 );

        f.emit( init, 0, Opcode::RET );
        f.emit( main, 0, Opcode::STORE, "pc", { 0, value } );
        f.emit( main, 0, Opcode::LOAD, "lp", { 0, 0 } );

        const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 17, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_main_abi_has_zero_argc_and_null_argv_sentinel )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto pointer_bytes = f.pointer_bytes();
        const auto main = f.function( "main", { 4, pointer_bytes },
            { pointer_bytes, 4, pointer_bytes } );

        auto good = f.expect_equal( main, 0, { 1, Descriptor::PARAMETER }, 0, 4 );

        f.emit( main, good, Opcode::LOAD, "lp", { 1, 2 } );

        good = f.expect_equal( main, good, { 1, Descriptor::LOCAL }, 0, pointer_bytes );
        const auto value = f.constant( 17, 4 );

        f.emit( main, good, Opcode::STORE, "pc", { 0, value } );
        f.emit( main, good, Opcode::LOAD, "lp", { 0, 0 } );

        good = f.expect_equal( main, good, { 0, Descriptor::LOCAL }, 17, 4 );
        f.emit( main, good, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_uninitialized_locals_fail_and_executor_can_restart )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4, 4 } );
        f.emit( main, 0, Opcode::COPY, "ll", { 0, 1 } );
        f.emit( main, 0, Opcode::RET );

        for ( unsigned run = 0; run < 2; ++run )
        {
            const auto run_result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = run_result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_fault( {
                .expected = mem::FaultKind::Uninitialized,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->num_states(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state().id,
                .expected = 0u,
            } );
        }

        f.program.function_ref( main ).basic_block_ref( 0 )
            .instruction_ref( 0 ).set_opcode( Opcode::RET );

        const auto run_result_2 = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result_2,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::Uninitialized,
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

SYMSALA_TEST( executor_startup_statics_need_initialization_before_reading )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 4 } );
        const auto global = f.global( 4 );

        f.emit( main, 0, Opcode::COPY, "ls", { 0, global } );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( {
            .expected = mem::FaultKind::Uninitialized,
        } );
    } );
}

SYMSALA_TEST( executor_startup_malformed_entry_signatures_are_rejected )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        const auto pointer_bytes = test::pointer_bytes( bits );

        for ( const auto params : { std::initializer_list< u64 >{ 2 },
            { pointer_bytes, 4 }, { pointer_bytes, 8, pointer_bytes },
            { pointer_bytes, 4, pointer_bytes, 4 } } )
        {
            ExecutorFixture f( bits );

            const auto main = f.function( "main", {}, params );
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
        }
    } );
}

SYMSALA_TEST( executor_startup_external_entry_is_not_silently_executed )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.program.function_ref( main ).set_external( true );
        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Incomplete,
        } );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
    } );
}

SYMSALA_TEST( executor_startup_missing_entry_function_or_block_is_rejected )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );

        f.program.push_back_function( "main" );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );

        f.program.set_entry_function( 9 );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );
    } );
}

SYMSALA_TEST( executor_startup_initializer_does_not_inherit_entry_arguments )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto pointer_bytes = f.pointer_bytes();
        const auto init = f.function(
            sala::Program::static_initializer_name(), {}, { 4 } );
        const auto main = f.function( "main", {}, { pointer_bytes } );

        f.program.set_entry_function( main );
        f.emit( init, 0, Opcode::RET );
        f.emit( main, 0, Opcode::RET );

        SYMSALA_CHECK_THROWS_AS( exc::ExecError,
            f.run() );
        f.check_incomplete( {
            .expected = mem::IncompleteKind::Unsupported,
        } );
    } );
}

SYMSALA_TEST( executor_startup_zero_size_storage_can_be_created_and_retired )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function( "main", { 0 } );
        f.global( 0 );
        f.program.push_back_constant();

        f.emit( main, 0, Opcode::RET );

        const auto run_result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = run_result,
            .expected = exec::RunResult::Exhausted,
        } );
    } );
}

SYMSALA_TEST( executor_startup_setup_memory_failure_stops_initialization )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto stack : { false, true } )
        {
            ExecutorFixture f( bits );

            const auto main = f.function();
            f.global( 1 );
            const auto size = f.config.layout.max();
            if ( stack )
            {
                f.program.function_ref( main ).push_back_local_variable()
                    .set_num_bytes( size );
            }
            else
                f.global( size );

            f.emit( main, 0, Opcode::RET );

            for ( unsigned attempt = 0; attempt < 2; ++attempt )
            {
                SYMSALA_CHECK_THROWS_AS( exc::ExecError,
                    f.run() );
                f.check_incomplete( {
                    .expected = mem::IncompleteKind::ResourceLimit,
                } );
                SYMSALA_CHECK( f.state().frames.empty() );
            }
        }
    } );
}

SYMSALA_TEST( executor_startup_native_object_sizes_are_not_narrowed )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto stack : { false, true } )
        {
            ExecutorFixture f( bits );

            const auto main = f.function();
            if ( stack )
            {
                f.program.function_ref( main ).push_back_local_variable()
                    .set_num_bytes( u64( 1 ) << 32 );
            }
            else
                f.global( u64( 1 ) << 32 );

            f.emit( main, 0, Opcode::RET );

            if ( bits == 32 )
            {
                if ( stack )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.run(),
                        .expected = exec::RunResult::Incomplete,
                    } );
                }
                else
                {
                    SYMSALA_CHECK_THROWS_AS( exc::ExecError,
                        f.run() );
                }

                f.check_incomplete( {
                    .expected = mem::IncompleteKind::Unsupported,
                } );
            }
            else
            {
                const auto run_result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = run_result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_completed();
            }
        }
    } );
}

} // namespace sala::sym::test
