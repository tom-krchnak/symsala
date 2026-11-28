#include "fixture/external.hpp"
#include "utils/string.hpp"


namespace sala::sym::test
{

using Status = exec::State::Status;

SYMSALA_TEST( termination_calls )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "abort", "__assert_fail", "exit" } )
        {
            subtest( name, [ & ]
            {
                ExternalFixture f( bits );

                const auto main = f.function( "main", { 4 } );
                const auto initial = f.constant( 41, 4 );
                const auto changed = f.constant( 99, 4 );
                const auto null = f.constant( 0, f.pointer_bytes() );
                const auto code = f.constant( 7, 4 );
                f.emit( main, 0, Opcode::COPY, "lc", { 0, initial } );
                if ( name == "abort" )
                {
                    const auto callee = f.external( name );
                    f.emit( main, 0, Opcode::CALL, "f", { callee } );
                }
                else if ( name == "exit" )
                {
                    const auto callee = f.external( name, { 4 } );
                    f.emit( main, 0, Opcode::CALL, "fc", { callee, code } );
                }
                else
                {
                    const auto ptr = f.pointer_bytes();
                    const auto callee = f.external( name, { ptr, ptr, 4, ptr } );
                    f.emit( main, 0, Opcode::CALL, "fcccc", { callee, null, null, code, null } );
                }
                f.emit( main, 0, Opcode::COPY, "lc", { 0, changed } );
                f.emit( main, 0, Opcode::HALT );

                for ( unsigned run = 0; run < 2; ++run )
                {
                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Exhausted,
                    } );
                    f.check_stopped( { .expected = name == "exit"
                        ? Status::Completed
                        : Status::Aborted } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.state().frames.size(),
                        .expected = 1u,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.state().frame().loc.instr,
                        .expected = 1u,
                    } );
                    const auto slot = *f.state().frame().locals[ 0 ].numeral_u64();
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.storage( f.state() ).read( slot ).value.numeral_u64(),
                        .expected = 41u,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.executor->statistics().exec.aborted,
                        .expected = statistics_count( name == "exit" ? 0 : 1 ),
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.executor->statistics().exec.completed,
                        .expected = statistics_count( name == "exit" ? 1 : 0 ),
                    } );
                }
            } );
        }
    } );
}

SYMSALA_TEST( nested_termination )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "abort", "__assert_fail", "exit" } )
        {
            subtest( name, [ & ]
            {
                ExternalFixture f( bits );

                const auto main = f.function( "main", { 4 } );
                const auto wrapper = f.function( "wrapper" );
                const auto initial = f.constant( 41, 4 );
                const auto changed = f.constant( 99, 4 );
                f.emit( main, 0, Opcode::COPY, "lc", { 0, initial } );
                f.emit( main, 0, Opcode::CALL, "f", { wrapper } );
                f.emit( main, 0, Opcode::COPY, "lc", { 0, changed } );
                f.emit( main, 0, Opcode::HALT );
                if ( name == "abort" )
                {
                    const auto callee = f.external( name );
                    f.emit( wrapper, 0, Opcode::CALL, "f", { callee } );
                }
                else if ( name == "exit" )
                {
                    const auto callee = f.external( name, { 4 } );
                    f.emit( wrapper, 0, Opcode::CALL, "fc", { callee, initial } );
                }
                else
                {
                    const auto ptr = f.pointer_bytes();
                    const auto callee = f.external( name, { ptr, ptr, 4, ptr } );
                    const auto null = f.constant( 0, ptr );
                    f.emit( wrapper, 0, Opcode::CALL, "fcccc",
                        { callee, null, null, initial, null } );
                }
                f.emit( wrapper, 0, Opcode::HALT );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_stopped( { .expected = name == "exit"
                    ? Status::Completed
                    : Status::Aborted } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frames.size(),
                    .expected = 2u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.func,
                    .expected = wrapper,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.instr,
                    .expected = 0u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frames[ 0 ].loc.instr,
                    .expected = 1u,
                } );
                const auto slot = *f.state().frames[ 0 ].locals[ 0 ].numeral_u64();
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.storage( f.state() ).read( slot ).value.numeral_u64(),
                    .expected = 41u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( initializer_termination )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "abort", "__assert_fail", "exit" } )
        {
            subtest( name, [ & ]
            {
                ExternalFixture f( bits );

                const auto main = f.function( "main" );
                const auto init = f.function( sala::Program::static_initializer_name() );
                if ( name == "abort" )
                {
                    const auto callee = f.external( name );
                    f.emit( init, 0, Opcode::CALL, "f", { callee } );
                }
                else if ( name == "exit" )
                {
                    const auto callee = f.external( name, { 4 } );
                    const auto zero = f.constant( 0, 4 );
                    f.emit( init, 0, Opcode::CALL, "fc", { callee, zero } );
                }
                else
                {
                    const auto ptr = f.pointer_bytes();
                    const auto callee = f.external( name, { ptr, ptr, 4, ptr } );
                    const auto null = f.constant( 0, ptr );
                    const auto line = f.constant( 1, 4 );
                    f.emit( init, 0, Opcode::CALL, "fcccc",
                        { callee, null, null, line, null } );
                }
                f.emit( init, 0, Opcode::HALT );
                f.emit( main, 0, Opcode::HALT );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_stopped( { .expected = name == "exit"
                    ? Status::Completed
                    : Status::Aborted } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.func,
                    .expected = init,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.instr,
                    .expected = 0u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( target_precedence )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "abort", "__assert_fail", "exit" } )
        {
            for ( const bool external : { false, true } )
            {
                subtest( name + ( external ? "/external" : "/defined" ), [ & ]
                {
                    ExternalFixture f( bits );

                    f.cover_error_call( name );
                    const auto main = f.function( "main" );
                    const auto callee = f.function( name );
                    f.program.function_ref( callee ).set_external( external );
                    f.emit( main, 0, Opcode::CALL, "f", { callee } );
                    f.emit( main, 0, Opcode::HALT );
                    f.emit( callee, 0, Opcode::HALT );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Covered,
                    } );
                    f.check_stopped( { .expected = Status::Covered } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.state().frame().loc.func,
                        .expected = main,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.state().frame().loc.instr,
                        .expected = 0u,
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( defined_functions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "abort", "__assert_fail", "exit" } )
        {
            subtest( name, [ & ]
            {
                ExternalFixture f( bits );

                const auto main = f.function( "main" );
                const auto callee = f.function( name );
                const auto marker = f.global( 4 );
                const auto value = f.constant( 41, 4 );
                f.emit( main, 0, Opcode::CALL, "f", { callee } );
                f.emit( main, 0, Opcode::COPY, "sc", { marker, value } );
                f.emit( main, 0, Opcode::RET );
                f.emit( callee, 0, Opcode::RET );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_completed();
                const auto slot = *f.state().statics[ marker ].numeral_u64();
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.storage( f.state() ).read( slot ).value.numeral_u64(),
                    .expected = 41u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( argument_fault )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalFixture f( bits );

        const auto main = f.function( "main", { 4 } );
        const auto callee = f.external( "exit", { 4 } );
        f.emit( main, 0, Opcode::CALL, "fl", { callee, 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::Uninitialized } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( exact_names )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "abort_extra", "__assert_fail_extra", "exit_extra" } )
        {
            subtest( name, [ & ]
            {
                ExternalFixture f( bits );

                const auto main = f.function( "main" );
                const auto callee = f.external( name );
                f.emit( main, 0, Opcode::CALL, "f", { callee } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Incomplete,
                } );
                f.check_incomplete();
                SYMSALA_CHECK( util::contains( f.failure< mem::Incomplete >().reason, name ) );
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_exit_code )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalFixture f( bits );

        const auto main = f.function( "main", { 4, f.pointer_bytes() } );
        const auto nondet = f.external( "__VERIFIER_nondet_uint", { f.pointer_bytes() } );
        const auto stop = f.external( "exit", { 4 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
        f.emit( main, 0, Opcode::CALL, "fl", { stop, 0 } );
        f.emit( main, 0, Opcode::HALT );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_stopped( { .expected = Status::Completed } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state().inputs.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( !f.state().inputs[ 0 ].value.is_numeral() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->statistics().solver.queries,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( astar_termination )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool exited : { false, true } )
        {
            subtest( exited ? "exit" : "abort", [ & ]
            {
                ExternalFixture f( bits );

                f.cover_error_call();
                f.config.search.strategy = search::Strategy::AStar;
                const auto main = f.function( "main" );
                const auto target = f.external( "reach_error" );
                if ( exited )
                {
                    const auto stop = f.external( "exit", { 4 } );
                    const auto zero = f.constant( 0, 4 );
                    f.emit( main, 0, Opcode::CALL, "fc", { stop, zero } );
                }
                else
                {
                    const auto stop = f.external( "abort" );
                    f.emit( main, 0, Opcode::CALL, "f", { stop } );
                }
                f.emit( main, 0, Opcode::CALL, "f", { target } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_stopped( { .expected = exited
                    ? Status::Completed
                    : Status::Aborted } );
            } );
        }
    } );
}

SYMSALA_TEST( sibling_incompleteness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalFixture f( bits );

        const auto main = f.function( "main", { 4, f.pointer_bytes(), 1 } );
        const auto nondet = f.external( "__VERIFIER_nondet_uint", { f.pointer_bytes() } );
        const auto stop = f.external( "abort" );
        const auto unsupported = f.external( "other_function" );
        const auto zero = f.constant( 0, 4 );
        const auto aborted = f.block( main );
        const auto incomplete = f.block( main );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
        f.emit( main, 0, Opcode::EQUAL, "llc", { 2, 0, zero }, "u" );
        f.emit( main, 0, Opcode::BRANCH, "l", { 2 } );
        auto &branch = f.program.function_ref( main ).basic_block_ref( 0 );
        branch.push_back_successor( aborted );
        branch.push_back_successor( incomplete );
        f.emit( main, aborted, Opcode::CALL, "f", { stop } );
        f.emit( main, incomplete, Opcode::CALL, "f", { unsupported } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Incomplete,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        unsigned aborted_count = 0;
        unsigned incomplete_count = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            aborted_count += state.status() == Status::Aborted;
            incomplete_count += state.status() == Status::Incomplete;
            SYMSALA_CHECK_EQUAL( {
                .actual = state.inputs.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.frame().loc.instr,
                .expected = 0u,
            } );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = aborted_count,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = incomplete_count,
            .expected = 1u,
        } );
    } );
}

} // namespace sala::sym::test
