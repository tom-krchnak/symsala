#include "exec/fixture/finite_input.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( real_history_and_typed_confirmation )
{
    for ( auto bits : { 32u, 64u } )
    {
        FiniteInputFixture f( bits );
        const auto result = f.probe();
        SYMSALA_CHECK( result.recognized && result.states > 1 && result.candidate );
        const auto &test = *result.candidate;
        SYMSALA_CHECK( test.inputs.size() == 2 && test.inputs[ 0 ].low == f.first &&
                       test.inputs[ 1 ].low == f.second && test.inputs[ 0 ].width == 16 &&
                       test.inputs[ 0 ].type == InputType::UShort );
        auto confirms = [ & ]( const ConcreteTestCase &candidate )
        {
            return exec::Executor::confirms( Program( f.program ), f.config, candidate );
        };
        SYMSALA_CHECK( confirms( test ) );
        auto wrong = test;
        wrong.inputs[ 0 ].type = InputType::Short;
        SYMSALA_CHECK( !confirms( wrong ) );
        wrong = test;
        wrong.inputs.pop_back();
        SYMSALA_CHECK( !confirms( wrong ) );
        wrong = test;
        wrong.inputs.push_back( test.inputs[ 0 ] );
        SYMSALA_CHECK( !confirms( wrong ) );
        wrong = test;
        wrong.inputs[ 0 ].low = 1; // in the hole, not a range alphabet
        SYMSALA_CHECK( !confirms( wrong ) );
    }
}

SYMSALA_TEST( relocated_globals_and_signed_arithmetic )
{
    FiniteInputFixture f;
    const auto init = f.function( sala::Program::static_initializer_name() );
    const auto address = f.global( f.pointer_bytes() ), scalar = f.global( 2 );
    const auto twice = f.constant( 0xfe02, 2 ), two = f.constant( 2, 2 );
    f.emit( init, 0, Opcode::ADDRESS, "ss", { address, scalar } );
    f.emit( init, 0, Opcode::STORE, "sc", { address, twice } );
    f.emit( init, 0, Opcode::DIV, "ssc", { scalar, scalar, two }, "s" );
    f.emit( init, 0, Opcode::RET );
    f.replace( f.main, 0, 0, Opcode::LOAD, "ls", { 3, address } );

    const auto result = f.probe();
    SYMSALA_CHECK( result.candidate && result.candidate->inputs.size() == 1 );
    SYMSALA_CHECK( result.candidate->inputs[0].low == f.second );
    SYMSALA_CHECK( exec::Executor::confirms( Program( f.program ), f.config, *result.candidate ) );
}

SYMSALA_TEST( constant_table_limit_counts_entries_and_is_inclusive )
{
    FiniteInputFixture f;
    while ( f.program.constants().size() < finite::max_constant_entries )
        f.constant( 0, 1 );

    SYMSALA_CHECK( f.probe().candidate.has_value() );

    f.constant( 0, 1 );
    const auto result = f.probe();

    SYMSALA_CHECK( !result.recognized );
    SYMSALA_CHECK( !result.candidate );
    SYMSALA_CHECK( !result.transitions );
}

SYMSALA_TEST( depth_limit_counts_inputs_and_is_inclusive )
{
    for ( const auto depth : { finite::max_input_depth,
        finite::max_input_depth + 1 } )
    {
        FiniteInputFixture f;
        f.reach_on_input( depth );

        const auto result = f.probe();
        SYMSALA_CHECK( result.recognized );

        if ( depth == finite::max_input_depth )
        {
            SYMSALA_CHECK( result.candidate );
            SYMSALA_CHECK( result.candidate->inputs.size() == depth );
            SYMSALA_CHECK( exec::Executor::confirms(
                Program( f.program ), f.config, *result.candidate ) );
        }
        else
        {
            SYMSALA_CHECK( !result.candidate );
            // The target one input past the cutoff really is reachable.
            ConcreteTestCase test;
            test.inputs.resize( depth, { InputType::UShort, 16, f.second } );
            SYMSALA_CHECK( exec::Executor::confirms(
                Program( f.program ), f.config, test ) );
        }
    }
}

SYMSALA_TEST( exhaust_only_the_probe_queue )
{
    FiniteInputFixture f;
    f.replace( f.step, f.compare, 0, Opcode::EQUAL, "lpc", { 0, 2, f.never }, "u" );
    const auto result = f.probe();
    SYMSALA_CHECK( result.recognized && !result.candidate );
    SYMSALA_CHECK( result.transitions == 2 * result.states && result.states < 12 );
}

SYMSALA_TEST( reject_unsafe_frames_types_and_guards )
{
    for ( int fault = 0; fault < 8; ++fault )
    {
        FiniteInputFixture f;
        switch ( fault )
        {
            case 0: // Would read a callee local never initialized by this call.
                f.replace( f.step, f.update, 0, Opcode::STORE, "pl", { 0, 1 } );
                break;
            case 1: // Partial overwrite of the caller's slot.
                f.replace( f.step, f.update, 0, Opcode::STORE, "pl", { 0, 0 } );
                break;
            case 2: // Numeric address observation.
                f.replace( f.step, 0, 0, Opcode::EQUAL, "lpp", { 0, 0, 0 }, "u" );
                break;
            case 3: // Comparison uses the previous command, not the current input.
                f.replace( f.main, f.loop, 3, Opcode::UNEQUAL, "llc", { 2, 3, f.never }, "u" );
                break;
            case 4: // Escaping stack address.
                f.replace( f.step, f.update, 0, Opcode::ADDRESS, "sl", { f.global( 4 ), 1 } );
                break;
            case 5: // Hidden external effect.
                f.replace( f.step, f.update, 0, Opcode::CALL, "f", { f.external( "opaque" ) } );
                break;
            case 6: // Change input return width (the signature remains pointer-sized).
                f.replace( f.main, f.loop, 0, Opcode::ADDRESS, "ll", { 1, 2 } );
                break;
            case 7: // Faulting arithmetic may not synthesize a default result.
                f.replace( f.step, f.update, 0, Opcode::DIV, "lpc", { 1, 2, f.constant( 0, 2 ) }, "s" );
                break;
        }
        SYMSALA_CHECK( !f.probe().candidate );
    }
}

SYMSALA_TEST( bounded_shape_fallback_leaves_baseline_intact )
{
    FiniteInputFixture f;
    // NOP is a normal executor instruction, not in the scalar whitelist.
    f.replace( f.main, f.loop, 2, Opcode::NOP, "", {} );
    const auto result = f.probe();
    SYMSALA_CHECK( !result.recognized && !result.candidate && !result.transitions );
    f.config.search.strategy = search::Strategy::AStar;
    SYMSALA_CHECK( f.run() == exec::RunResult::Covered );
}

} // namespace sala::sym::test
