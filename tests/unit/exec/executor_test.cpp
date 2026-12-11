#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/executor.hpp"

#include <string_view>
#include <utility>

namespace sala::sym::test
{

SYMSALA_TEST( run_result_names )
{
    SYMSALA_CHECK_EQUAL( {
        .actual = std::string_view( to_string( exec::RunResult::Exhausted ) ),
        .expected = "exhausted",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = std::string_view( to_string( exec::RunResult::Covered ) ),
        .expected = "covered",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = std::string_view( to_string( exec::RunResult::Incomplete ) ),
        .expected = "incomplete",
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        to_string( static_cast< exec::RunResult >( 99 ) ) );
}

SYMSALA_TEST( modifier_strings )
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

SYMSALA_TEST( empty_entry_restart )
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

SYMSALA_TEST( nonzero_entry_index )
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

SYMSALA_TEST( storage_and_advancement )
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

SYMSALA_TEST( jump_destination )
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

SYMSALA_TEST( initializer_statics )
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

SYMSALA_TEST( empty_initializer )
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

SYMSALA_TEST( initializer_stack_retirement )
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

SYMSALA_TEST( entry_return_buffer )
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

SYMSALA_TEST( entry_argument_lifetime )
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

SYMSALA_TEST( main_abi )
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

SYMSALA_TEST( uninitialized_local_restart )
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

SYMSALA_TEST( uninitialized_statics )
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

SYMSALA_TEST( invalid_entry_signature )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        const auto pointer_bytes = test::pointer_bytes( bits );

        const std::array< std::initializer_list< u64 >, 4 > params_cases =
        {{
            { 2 },
            { pointer_bytes, 4 },
            { pointer_bytes, 8, pointer_bytes },
            { pointer_bytes, 4, pointer_bytes, 4 },
        }};

        for_subtests( combinations( params_cases ),
            [ & ]( const auto params )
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
        } );
    } );
}

SYMSALA_TEST( external_entry )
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

SYMSALA_TEST( missing_entry )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );
    } );
}

SYMSALA_TEST( entry_without_basic_blocks )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        f.program.push_back_function( "main" );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );
    } );
}

SYMSALA_TEST( out_of_bounds_entry_index )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExecutorFixture f( bits );

        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );
        f.program.set_entry_function( 9 );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.run() );
    } );
}

SYMSALA_TEST( initializer_arguments )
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

SYMSALA_TEST( zero_size_storage )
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

SYMSALA_TEST( setup_memory_failure )
{
    const std::array stack_cases = { false, true };

    for_subtests( combinations( pointer_widths, stack_cases ),
        [ & ]( u32 bits, const auto stack )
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
    } );
}

SYMSALA_TEST( native_object_sizes )
{
    const std::array stack_cases = { false, true };

    for_subtests( combinations( pointer_widths, stack_cases ),
        [ & ]( u32 bits, const auto stack )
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
    } );
}

} // namespace sala::sym::test
