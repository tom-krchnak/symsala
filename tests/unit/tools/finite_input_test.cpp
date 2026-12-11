#include "tools/fixture/finite_input.hpp"
#include "finite_trial.hpp"
#include "fixture/combinations.hpp"
#include "utils/string.hpp"


namespace sala::sym::test
{

#ifdef __linux__

SYMSALA_TEST( finite_confirmation_does_not_publish )
{
    FiniteInputCliFixture f;
    bool initialized = false;
    f.config.output.on_create = [ & ]( const auto & ) { initialized = true; };
    Program input( f.program );

    const auto trial = try_finite_input( input, f.config );

    SYMSALA_CHECK( trial && trial->confirmed && trial->probe.candidate );
    SYMSALA_CHECK( !initialized );
    SYMSALA_CHECK( !std::filesystem::exists( f.config.output.directory ) );
}

SYMSALA_TEST( finite_coverage_reports_publication )
{
    const std::array generation_modes = { false, true };

    for_subtests( combinations( pointer_widths, generation_modes ),
        [ & ]( const u32 bits, const bool generate )
    {
        FiniteInputCliFixture f( bits );
        f.config.output.generate_tests = generate;

        SYMSALA_CHECK( f.run( true ) );
        const auto text = f.out.str();
        SYMSALA_CHECK( util::contains( text,
            "Finite input: confirmed (2 typed inputs)\n" ) );
        SYMSALA_CHECK( util::contains( text, "COVERED(error-call)\n" ) );
        SYMSALA_CHECK( util::contains( text,
            "Property: error-call coverage\nTarget: observe\n" ) );
        SYMSALA_CHECK( util::contains( text, generate
            ? "Tests generated: 1\nTests written: 1\n"
            : "Test generated: no\n" ) );
        SYMSALA_CHECK( !util::contains( text, "Generation failure:" ) );
        SYMSALA_CHECK( !util::contains( text, "Hit (state" ) );
        SYMSALA_CHECK( !util::contains( text, "Statistics:" ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = std::filesystem::exists(
                f.config.output.directory / "tests" / "test0001.xml" ),
            .expected = generate,
        } );
        SYMSALA_CHECK( f.err.str().empty() );
    } );
}

SYMSALA_TEST( finite_coverage_without_output )
{
    FiniteInputCliFixture f;
    f.config.output.enabled = f.config.output.generate_tests = false;

    SYMSALA_CHECK( f.run() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.out.str(),
        .expected = "COVERED(error-call)\n",
    } );
    SYMSALA_CHECK( !std::filesystem::exists( f.config.output.directory ) );
    SYMSALA_CHECK( f.err.str().empty() );
}

#endif // __linux__

SYMSALA_TEST( coverage_survives_publication_failure )
{
    const std::array execution_modes = { false, true };
    const std::array verbosity_modes = { false, true };

    for_subtests( combinations( execution_modes, verbosity_modes ),
        [ & ]( const bool executor, const bool verbose )
    {
        FiniteInputCliFixture f;
        if ( executor )
            f.use_executor();

        bool initialized = false;
        f.config.output.on_create = [ & ]( const auto &directory )
        {
            initialized = true;
            std::filesystem::remove_all( directory / ".pending" );
        };

        SYMSALA_CHECK_THROWS_AS( output::Failure, f.run( verbose ) );
        SYMSALA_CHECK( initialized );
        const auto text = f.out.str();
        SYMSALA_CHECK( util::contains( text, "COVERED(error-call)\n" ) );
        SYMSALA_CHECK( !util::contains( text, "UNKNOWN(error-call)" ) );
        if ( verbose )
        {
            SYMSALA_CHECK( util::contains( text,
                "Tests generated: 1\nTests written: 0\n" ) );
            SYMSALA_CHECK( util::contains( text, "Generation failure:" ) );
#ifdef __linux__
            SYMSALA_CHECK_EQUAL( {
                .actual = util::contains( text, "Finite input: confirmed" ),
                .expected = !executor,
            } );
#endif // __linux__
        }
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = text,
                .expected = "COVERED(error-call)\n",
            } );
        }
        SYMSALA_CHECK( !std::filesystem::exists(
            f.config.output.directory / "tests" / "test0001.xml" ) );
        SYMSALA_CHECK( f.err.str().empty() );
    } );
}

SYMSALA_TEST( unrecognized_finite_input_uses_executor )
{
    FiniteInputCliFixture f;
    f.replace( f.main, f.loop, 2, Opcode::NOP, "", {} );

    SYMSALA_CHECK( f.run( true ) );
    const auto text = f.out.str();
    SYMSALA_CHECK( util::contains( text, "COVERED(error-call)\n" ) );
    SYMSALA_CHECK( !util::contains( text, "Finite input: confirmed" ) );
    SYMSALA_CHECK( util::contains( text,
        "Tests generated: 1\nTests written: 1\n" ) );
    SYMSALA_CHECK( util::contains( text, "Hit (state" ) );
    SYMSALA_CHECK( std::filesystem::exists(
        f.config.output.directory / "tests" / "test0001.xml" ) );
    SYMSALA_CHECK( f.err.str().empty() );
}

} // namespace sala::sym::test
