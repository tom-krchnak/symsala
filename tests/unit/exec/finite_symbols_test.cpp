#include "exec/fixture/finite_symbols.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( finite_inputs_share_scalar_identity_and_aliases_with_execution )
{
    using Input = FiniteSymbolFixture::Input;
    const std::array inputs =
    {
        Input{ "__VERIFIER_nondet_int", InputType::Int },
        Input{ "__VERIFIER_nondet_uint", InputType::UInt },
        Input{ "__VERIFIER_nondet_u32", InputType::UInt },
        Input{ "__VERIFIER_nondet_char", InputType::Char },
        Input{ "__VERIFIER_nondet_uchar", InputType::UChar },
        Input{ "__VERIFIER_nondet_short", InputType::Short },
        Input{ "__VERIFIER_nondet_ushort", InputType::UShort }
    };

    for_subtests( combinations( pointer_widths, inputs ),
        [ & ]( const u32 bits, const Input &input )
    {
        FiniteSymbolFixture f( bits, input );
        const auto result = f.probe();

        SYMSALA_CHECK( result.recognized );
        SYMSALA_CHECK( result.candidate.has_value() );

        const auto &test = *result.candidate;
        SYMSALA_CHECK_EQUAL( {
            .actual = test.inputs.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = test.inputs.front().type,
            .expected = input.type
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = test.inputs.front().width,
            .expected = input_info( input.type, bits ).width
        } );

        SYMSALA_CHECK( exec::Executor::confirms(
            Program( f.program ), f.config, test ) );
    } );
}

SYMSALA_TEST( finite_input_type_whitelist_is_not_widened_by_shared_classification )
{
    using Input = FiniteSymbolFixture::Input;
    const std::array inputs =
    {
        Input{ "__VERIFIER_nondet_bool", InputType::Bool },
        Input{ "__VERIFIER_nondet_long", InputType::Long },
        Input{ "__VERIFIER_nondet_ulong", InputType::ULong },
        Input{ "__VERIFIER_nondet_size_t", InputType::SizeT },
        Input{ "__VERIFIER_nondet_ulonglong", InputType::ULongLong },
        Input{ "__VERIFIER_nondet_uint128", InputType::UInt128 },
        Input{ "__VERIFIER_nondet_float", InputType::Float },
        Input{ "__VERIFIER_nondet_double", InputType::Double }
    };

    for_subtests( combinations( pointer_widths, inputs ),
        [ & ]( const u32 bits, const Input &input )
    {
        FiniteSymbolFixture f( bits, input );
        const auto result = f.probe();

        SYMSALA_CHECK( !result.recognized );
        SYMSALA_CHECK( !result.candidate );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.transitions,
            .expected = 0u
        } );
    } );
}

SYMSALA_TEST( finite_input_aliases_keep_external_and_signature_checks )
{
    const std::array names = { "__VERIFIER_nondet_uint", "__VERIFIER_nondet_u32" };
    const std::array modes = { false, true };

    for_subtests( combinations( pointer_widths, names, modes ),
        [ & ]( const u32 bits, const char *name, const bool internal )
    {
        FiniteSymbolFixture f( bits, { name, InputType::UInt } );
        auto &function = f.program.function_ref( f.input_function );
        if ( internal )
        {
            function.set_external( false );
            f.emit( f.input_function, 0, Opcode::RET );
        }
        else
            function.push_back_parameter().set_num_bytes( f.pointer_bytes() );

        const auto result = f.probe();
        SYMSALA_CHECK( !result.recognized );
        SYMSALA_CHECK( !result.candidate );
    } );
}

} // namespace sala::sym::test
