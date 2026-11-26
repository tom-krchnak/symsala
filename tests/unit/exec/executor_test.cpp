#include "framework.hpp"
#include "fixture/executor.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( executor_startup )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';
        const auto pointer_bytes = bits / 8;

        subtest( prefix + "empty_entry_runs_and_restarts", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "entry_index_is_not_assumed_to_be_zero", [ = ]
        {
            ExecutorFixture f( bits );

            const auto unused = f.function( "unused" );
            f.emit( unused, 0, Opcode::__INVALID__ );

            const auto main = f.function();
            f.program.set_entry_function( main );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "constants_locals_and_instruction_advancement", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 } );
            const auto seven = f.constant( 7, 4 );
            const auto three = f.constant( 3, 4 );

            f.emit( main, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { seven, Descriptor::CONSTANT } } );
            f.emit( main, 0, Opcode::ADD, { { 0, Descriptor::LOCAL },
                { 0, Descriptor::LOCAL }, { three, Descriptor::CONSTANT } }, Modifier::UNSIGNED );

            const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 10, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "jump_starts_at_the_first_destination_instruction", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 } );
            const auto target = f.block( main );
            const auto value = f.constant( 42, 4 );

            f.emit( main, 0, Opcode::NOP );
            f.emit( main, 0, Opcode::NOP );
            f.emit( main, 0, Opcode::JUMP );

            f.program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( target );
            f.emit( main, target, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { value, Descriptor::CONSTANT } } );

            const auto good = f.expect_equal( main, target, { 0, Descriptor::LOCAL }, 42, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "initializer_runs_before_entry_and_preserves_statics", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( sala::Program::static_initializer_name() );
            const auto main = f.function( "main", { 4 } );

            f.program.set_entry_function( main );
            const auto global = f.global( 4 );
            const auto value = f.constant( 42, 4 );

            f.emit( init, 0, Opcode::COPY,
                { { global, Descriptor::STATIC }, { value, Descriptor::CONSTANT } } );
            f.emit( init, 0, Opcode::RET );
            f.emit( main, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { global, Descriptor::STATIC } } );

            const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 42, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "empty_initializer_transfers_to_entry", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "initializer_stack_is_retired_before_entry", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( sala::Program::static_initializer_name(),
                { 4, pointer_bytes } );
            const auto main = f.function( "main", { pointer_bytes, 4 } );

            f.program.set_entry_function( main );
            const auto global = f.global( pointer_bytes );
            const auto value = f.constant( 42, 4 );

            f.emit( init, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { value, Descriptor::CONSTANT } } );
            f.emit( init, 0, Opcode::ADDRESS,
                { { 1, Descriptor::LOCAL }, { 0, Descriptor::LOCAL } } );
            f.emit( init, 0, Opcode::COPY,
                { { global, Descriptor::STATIC }, { 1, Descriptor::LOCAL } } );
            f.emit( init, 0, Opcode::RET );
            f.emit( main, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { global, Descriptor::STATIC } } );
            f.emit( main, 0, Opcode::LOAD,
                { { 1, Descriptor::LOCAL }, { 0, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "entry_return_buffer_is_writable", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 }, { pointer_bytes } );
            const auto value = f.constant( 17, 4 );

            f.emit( main, 0, Opcode::STORE,
                { { 0, Descriptor::PARAMETER }, { value, Descriptor::CONSTANT } } );
            f.emit( main, 0, Opcode::LOAD,
                { { 0, Descriptor::LOCAL }, { 0, Descriptor::PARAMETER } } );
            const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 17, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "entry_arguments_are_created_after_initializer_teardown", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( sala::Program::static_initializer_name(), { 4 } );
            const auto main = f.function( "main", { 4 }, { pointer_bytes } );

            f.program.set_entry_function( main );
            const auto value = f.constant( 17, 4 );

            f.emit( init, 0, Opcode::RET );
            f.emit( main, 0, Opcode::STORE,
                { { 0, Descriptor::PARAMETER }, { value, Descriptor::CONSTANT } } );
            f.emit( main, 0, Opcode::LOAD,
                { { 0, Descriptor::LOCAL }, { 0, Descriptor::PARAMETER } } );

            const auto good = f.expect_equal( main, 0, { 0, Descriptor::LOCAL }, 17, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "main_abi_has_zero_argc_and_null_argv_sentinel", [ = ]
        {
            ExecutorFixture f( bits );

            const auto main = f.function( "main", { 4, pointer_bytes },
                { pointer_bytes, 4, pointer_bytes } );

            auto good = f.expect_equal( main, 0, { 1, Descriptor::PARAMETER }, 0, 4 );

            f.emit( main, good, Opcode::LOAD,
                { { 1, Descriptor::LOCAL }, { 2, Descriptor::PARAMETER } } );

            good = f.expect_equal( main, good, { 1, Descriptor::LOCAL }, 0, pointer_bytes );
            const auto value = f.constant( 17, 4 );

            f.emit( main, good, Opcode::STORE,
                { { 0, Descriptor::PARAMETER }, { value, Descriptor::CONSTANT } } );
            f.emit( main, good, Opcode::LOAD,
                { { 0, Descriptor::LOCAL }, { 0, Descriptor::PARAMETER } } );

            good = f.expect_equal( main, good, { 0, Descriptor::LOCAL }, 17, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "uninitialized_locals_fail_and_executor_can_restart", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4, 4 } );
            f.emit( main, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { 1, Descriptor::LOCAL } } );
            f.emit( main, 0, Opcode::RET );

            for ( unsigned run = 0; run < 2; ++run )
            {
                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                f.fault( mem::FaultKind::Uninitialized );
                SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );
                SYMSALA_CHECK_EQUAL( f.state().id, 0u );
            }

            f.program.function_ref( main ).basic_block_ref( 0 )
                .instruction_ref( 0 ).set_opcode( Opcode::RET );
            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            f.executor.reset();

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );

        subtest( prefix + "statics_need_initialization_before_reading", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 } );
            const auto global = f.global( 4 );

            f.emit( main, 0, Opcode::COPY,
                { { 0, Descriptor::LOCAL }, { global, Descriptor::STATIC } } );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
        } );

        subtest( prefix + "malformed_entry_signatures_are_rejected", [ = ]
        {
            for ( const auto params : { std::initializer_list< u64 >{ 2 },
                { pointer_bytes, 4 }, { pointer_bytes, 8, pointer_bytes },
                { pointer_bytes, 4, pointer_bytes, 4 } } )
            {
                ExecutorFixture f( bits );
                const auto main = f.function( "main", {}, params );
                f.emit( main, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
                f.incomplete();
                SYMSALA_CHECK( !f.state().terminal->location );
            }
        } );

        subtest( prefix + "external_entry_is_not_silently_executed", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            f.program.function_ref( main ).set_external( true );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
            f.incomplete();
        } );

        subtest( prefix + "missing_entry_function_or_block_is_rejected", [ = ]
        {
            ExecutorFixture f( bits );

            SYMSALA_CHECK_THROWS_AS( f.run(), exc::Error );

            f.program.push_back_function( "main" );
            SYMSALA_CHECK_THROWS_AS( f.run(), exc::Error );

            f.program.set_entry_function( 9 );
            SYMSALA_CHECK_THROWS_AS( f.run(), exc::Error );
        } );

        subtest( prefix + "initializer_does_not_inherit_entry_arguments", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function(
                sala::Program::static_initializer_name(), {}, { 4 } );
            const auto main = f.function( "main", {}, { pointer_bytes } );

            f.program.set_entry_function( main );
            f.emit( init, 0, Opcode::RET );
            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_THROWS_AS( f.run(), exc::ExecError );
            f.incomplete();
        } );

        subtest( prefix + "zero_size_storage_can_be_created_and_retired", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 0 } );
            f.global( 0 );
            f.program.push_back_constant();

            f.emit( main, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
        } );

        subtest( prefix + "setup_memory_failure_stops_initialization", [ = ]
        {
            for ( const auto stack : { false, true } )
            {
                ExecutorFixture f( bits );
                const auto main = f.function();
                f.global( 1 );
                const auto size = bits == 32 ? u64( 0xffffffff ) : ~u64( 0 );
                if ( stack )
                    f.program.function_ref( main ).push_back_local_variable()
                        .set_num_bytes( size );
                else
                    f.global( size );

                f.emit( main, 0, Opcode::RET );

                for ( unsigned attempt = 0; attempt < 2; ++attempt )
                {
                    SYMSALA_CHECK_THROWS_AS( f.run(), exc::ExecError );
                    f.incomplete( mem::IncompleteKind::ResourceLimit );
                    SYMSALA_CHECK( f.state().frames.empty() );
                }
            }
        } );

        subtest( prefix + "native_object_sizes_are_not_narrowed", [ = ]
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
                        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
                    else
                        SYMSALA_CHECK_THROWS_AS( f.run(), exc::ExecError );

                    f.incomplete();
                }
                else
                {
                    SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                    f.completed();
                }
            }
        } );
    }
}

} // namespace sala::sym::test
