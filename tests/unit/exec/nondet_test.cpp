#include "fixture/nondet.hpp"
#include "utils/string.hpp"

#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( scalar_types_and_witnesses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto &entry : input_cases )
        {
            subtest( entry.suffix, [ & ]
            {
                NondetFixture f( bits );

                f.generation();
                const auto width = entry.width( bits );
                const auto main = f.function( "main", { width / 8, f.pointer_bytes() } );
                const auto input = f.input_function( entry );
                const auto target = f.external( "reach_error" );
                const auto low = entry.type == InputType::Bool
                    ? u64{ 1 }
                    : width >= 64
                        ? std::numeric_limits< u64 >::max()
                        : ( u64{ 1 } << width ) - 1;
                const auto high = width == 128 ? std::numeric_limits< u64 >::max() : 0;
                const auto literal = width == 128
                    ? f.wide_constant( low, high )
                    : f.constant( low, width / 8 );
                f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
                f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
                const auto good = f.equal_branch( main, 0, 0, literal );
                f.emit( main, good, Opcode::CALL, "f", { target } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Covered,
                } );
                const auto &state = f.covered_state();
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs[ 0 ].type,
                    .expected = entry.type,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs[ 0 ].width,
                    .expected = width,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs[ 0 ].value.width(),
                    .expected = width,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.inputs[ 0 ].location.instr,
                    .expected = 1u,
                } );
                const auto &test = f.check_test();
                SYMSALA_CHECK_EQUAL( {
                    .actual = test.concrete.inputs.size(),
                    .expected = 1u,
                } );
                const auto &value = test.concrete.inputs[ 0 ];
                SYMSALA_CHECK_EQUAL( {
                    .actual = value.type,
                    .expected = entry.type,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = value.width,
                    .expected = width,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = value.low,
                    .expected = low,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = value.high,
                    .expected = high,
                } );
                const auto xml = read_text( f.executor->output()->directory() / test.filename );
                const auto expected = "<input type=\"" + std::string( entry.c_type ) + "\">"
                    + input_decimal( value ) + "</input>";
                SYMSALA_CHECK( util::contains( xml, expected ) );
            } );
        }
    } );
}

SYMSALA_TEST( boolean_domain )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const u64 desired : { 0u, 1u, 2u } )
        {
            subtest( std::to_string( desired ), [ & ]
            {
                NondetFixture f( bits );

                f.cover_error_call();
                const auto main = f.function( "main", { 1, f.pointer_bytes() } );
                const auto input = f.external( "__VERIFIER_nondet_bool", { f.pointer_bytes() } );
                const auto target = f.external( "reach_error" );
                const auto literal = f.constant( desired, 1 );
                f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
                f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
                const auto good = f.equal_branch( main, 0, 0, literal );
                f.emit( main, good, Opcode::CALL, "f", { target } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = desired < 2
                        ? exec::RunResult::Covered
                        : exec::RunResult::Exhausted,
                } );
                for ( u64 i = 0; i < f.executor->num_states(); ++i )
                {
                    const auto &state = f.state( i );
                    SYMSALA_CHECK( state.status() == exec::State::Status::Completed
                        || state.status() == exec::State::Status::Covered );
                }
            } );
        }
    } );
}

SYMSALA_TEST( fresh_correlated_values )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetFixture f( bits );

        f.generation();
        const auto main = f.function( "main", { 8, 8, f.pointer_bytes(), f.pointer_bytes(), 8 } );
        const auto input = f.external( "__VERIFIER_nondet_ulonglong", { f.pointer_bytes() } );
        const auto target = f.external( "reach_error" );
        const auto one = f.constant( 1, 8 );
        const auto first = f.constant( 0xfffffffffffffffeULL, 8 );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 2, 0 } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 3, 1 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 2 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 3 } );
        f.emit( main, 0, Opcode::ADD, "llc", { 4, 0, one }, "u" );
        auto good = f.equal_branch( main, 0, 0, first );
        const auto condition = static_cast< u32 >(
            f.program.function_ref( main ).local_variables().size() );
        f.program.function_ref( main ).push_back_local_variable().set_num_bytes( 1 );
        const auto covered = f.block( main );
        const auto bad = f.block( main );
        f.emit( main, good, Opcode::EQUAL, "lll", { condition, 1, 4 }, "u" );
        f.emit( main, good, Opcode::BRANCH, "l", { condition } );
        auto &branch = f.program.function_ref( main ).basic_block_ref( good );
        branch.push_back_successor( bad );
        branch.push_back_successor( covered );
        f.emit( main, bad, Opcode::RET );
        f.emit( main, covered, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        const auto &events = f.covered_state().inputs;
        SYMSALA_CHECK_EQUAL( {
            .actual = events.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( !events[ 0 ].value.identical( events[ 1 ].value ) );
        const auto &test = f.check_test();
        SYMSALA_CHECK_EQUAL( {
            .actual = test.concrete.inputs.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = input_decimal( test.concrete.inputs[ 0 ] ),
            .expected = "18446744073709551614",
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = input_decimal( test.concrete.inputs[ 1 ] ),
            .expected = "18446744073709551615",
        } );
        const auto xml = read_text( f.executor->output()->directory() / test.filename );
        SYMSALA_CHECK( xml.find( "18446744073709551614" )
            < xml.find( "18446744073709551615" ) );
    } );
}

SYMSALA_TEST( callee_input_lifetime )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetFixture f( bits );

        f.generation();
        const auto main = f.function( "main", { 16, f.pointer_bytes() } );
        const auto wrapper = f.function( "wrapper", {}, { f.pointer_bytes() } );
        const auto input = f.external( "__VERIFIER_nondet_uint128", { f.pointer_bytes() } );
        const auto target = f.external( "reach_error" );
        const auto literal = f.wide_constant( 37, 0x8000000000000000ULL );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { wrapper, 1 } );
        const auto good = f.equal_branch( main, 0, 0, literal );
        f.emit( main, good, Opcode::CALL, "f", { target } );
        f.emit( wrapper, 0, Opcode::CALL, "fp", { input, 0 } );
        f.emit( wrapper, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.covered_state().inputs[ 0 ].location.func,
            .expected = wrapper,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.covered_state().frames.size(),
            .expected = 1u,
        } );
        const auto &test = f.check_test();
        SYMSALA_CHECK_EQUAL( {
            .actual = input_decimal( test.concrete.inputs[ 0 ] ),
            .expected = "170141183460469231731687303715884105765",
        } );
    } );
}

SYMSALA_TEST( unsupported_names )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string suffix : { "float_extra", "double_extra", "char_extra", "int128",
                "longlong", "u64", "bool_extra", "uint128_extra" } )
        {
            subtest( suffix, [ & ]
            {
                NondetFixture f( bits );

                const auto main = f.function( "main", { 4, f.pointer_bytes() } );
                const auto input = f.external( "__VERIFIER_nondet_" + suffix,
                    { f.pointer_bytes() } );
                f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
                f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Incomplete,
                } );
                f.check_incomplete();
                SYMSALA_CHECK( f.state().inputs.empty() );
            } );
        }
    } );
}

SYMSALA_TEST( floating_bit_patterns )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool twice : { false, true } )
        {
            subtest( twice ? "double" : "float", [ & ]
            {
                NondetFixture f( bits );

                f.cover_error_call();
                const auto width = twice ? 64u : 32u;
                const auto main = f.function( "main", { width / 8, f.pointer_bytes() } );
                const auto name = twice ? "__VERIFIER_nondet_double" : "__VERIFIER_nondet_float";
                const auto input = f.external( name, { f.pointer_bytes() } );
                const auto target = f.external( "reach_error" );
                const auto raw = twice ? 0xfff0000000000001ULL : 0x7f800001ULL;
                const auto literal = f.constant( raw, width / 8 );
                f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
                f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
                const auto good = f.equal_branch( main, 0, 0, literal );
                f.emit( main, good, Opcode::CALL, "f", { target } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Covered,
                } );
                const auto &event = f.covered_state().inputs[ 0 ];
                SYMSALA_CHECK_EQUAL( {
                    .actual = event.width,
                    .expected = width,
                } );
                SYMSALA_CHECK( event.value.is_bv() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = event.unsupported,
                    .expected = name,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( non_replayable_input )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool twice : { false, true } )
        {
            subtest( twice ? "double" : "float", [ & ]
            {
                NondetFixture f( bits );

                f.generation();
                const auto width = twice ? 64u : 32u;
                const auto main = f.function( "main", { 4, width / 8,
                    f.pointer_bytes(), f.pointer_bytes() } );
                const auto integer = f.external( "__VERIFIER_nondet_int", { f.pointer_bytes() } );
                const auto name = twice ? "__VERIFIER_nondet_double" : "__VERIFIER_nondet_float";
                const auto floating = f.external( name, { f.pointer_bytes() } );
                const auto target = f.external( "reach_error" );
                f.emit( main, 0, Opcode::ADDRESS, "ll", { 2, 0 } );
                f.emit( main, 0, Opcode::ADDRESS, "ll", { 3, 1 } );
                f.emit( main, 0, Opcode::CALL, "fl", { integer, 2 } );
                f.emit( main, 0, Opcode::CALL, "fl", { floating, 3 } );
                f.emit( main, 0, Opcode::CALL, "fl", { integer, 2 } );
                f.emit( main, 0, Opcode::CALL, "f", { target } );

                SYMSALA_CHECK_THROWS_AS( exc::Error,
                    f.run() );

                f.check_statistics();
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.executor->analysis().result(),
                    .expected = exec::RunResult::Covered,
                } );
                const auto &events = f.covered_state().inputs;
                SYMSALA_CHECK_EQUAL( {
                    .actual = events.size(),
                    .expected = 3u,
                } );
                SYMSALA_CHECK( events[ 0 ].unsupported.empty() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = events[ 1 ].unsupported,
                    .expected = name,
                } );
                SYMSALA_CHECK( events[ 2 ].unsupported.empty() );
                const auto &generated = f.executor->analysis().generation();
                SYMSALA_CHECK( generated.failure );
                SYMSALA_CHECK( util::contains( *generated.failure, name ) );
                SYMSALA_CHECK( generated.tests.empty() );
                SYMSALA_CHECK( !std::filesystem::exists(
                    f.executor->output()->directory() / "tests/test0001.xml" ) );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.executor->statistics().solver.queries,
                    .expected = statistics_count( 1 ),
                } );
            } );
        }
    } );
}

SYMSALA_TEST( invalid_signatures )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string suffix : { "bool", "ulonglong", "uint128" } )
        {
            for ( unsigned kind = 0; kind < 4; ++kind )
            {
                subtest( suffix + ":" + std::to_string( kind ), [ & ]
                {
                    NondetFixture f( bits );

                    const auto main = f.function( "main", { 16, f.pointer_bytes() } );
                    const auto name = "__VERIFIER_nondet_" + suffix;
                    const auto input = kind == 0
                        ? f.external( name )
                        : f.external( name, { kind == 1 ? f.pointer_bytes() - 1
                            : f.pointer_bytes() } );
                    const auto byte = f.constant( 0, 1 );
                    f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
                    if ( kind == 2 )
                        f.emit( main, 0, Opcode::CALL, "f", { input } );
                    else if ( kind == 3 )
                        f.emit( main, 0, Opcode::CALL, "fc", { input, byte } );
                    else
                        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Incomplete,
                    } );
                    f.check_incomplete();
                    SYMSALA_CHECK( f.state().inputs.empty() );
                } );
            }
        }
    } );
}

SYMSALA_TEST( return_buffer_fault )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string suffix : { "bool", "uint128" } )
        {
            subtest( suffix, [ & ]
            {
                NondetFixture f( bits );

                const auto main = f.function( "main", { 4 } );
                const auto input = f.external( "__VERIFIER_nondet_" + suffix,
                    { f.pointer_bytes() } );
                const auto initial = f.constant( 41, 4 );
                const auto changed = f.constant( 99, 4 );
                const auto null = f.constant( 0, f.pointer_bytes() );
                f.emit( main, 0, Opcode::COPY, "lc", { 0, initial } );
                f.emit( main, 0, Opcode::CALL, "fc", { input, null } );
                f.emit( main, 0, Opcode::COPY, "lc", { 0, changed } );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.state().frame().loc.instr,
                    .expected = 1u,
                } );
                const auto slot = *f.state().frame().locals[ 0 ].numeral_u64();
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.storage( f.state() ).read( slot ).value.numeral_u64(),
                    .expected = 41u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( output_width_validation )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        NondetFixture f( bits );

        f.generation();
        output::Session session( f.config.output, bits, "reach_error" );
        const ConcreteTestCase bad{ { { InputType::UInt, 32, 41 },
            { InputType::Long, bits == 32 ? 64u : 32u, 0 } } };
        const ConcreteTestCase good{ { { InputType::UInt, 32, 41 } } };

        SYMSALA_CHECK_THROWS_AS( output::Failure,
            session.publish( bad ) );

        SYMSALA_CHECK( !std::filesystem::exists( session.directory() / "tests/test0001.xml" ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = session.publish( good ),
            .expected = "tests/test0001.xml",
        } );
        const auto xml = read_text( session.directory() / "tests/test0001.xml" );
        SYMSALA_CHECK( util::contains( xml, "<input type=\"unsigned int\">41</input>" ) );
    } );
}

} // namespace sala::sym::test
