#include "run.hpp"
#include "finite_trial.hpp"
#include "report.hpp"


namespace sala::sym
{
namespace
{

bool complete_finite_input( ConcreteTestCase test, const ExecConfig &config,
    std::ostream &out, bool verbose )
{
    Analysis analysis( config.analysis );
    analysis.reset( config.analysis, config.output.generate_tests );
    analysis.finish( AnalysisResult::Covered );

    try
    {
        if ( config.output.generate_tests )
            analysis.generated( std::move( test ) );

        if ( config.output.enabled )
        {
            output::Session output( config.output, config.layout.ptr_bits,
                config.analysis.coverage().target );
            if ( config.output.generate_tests )
            {
                analysis.published( output.publish(
                    analysis.generation().tests.back().concrete ) );
            }
        }
    }
    catch ( const std::exception &error )
    {
        if ( analysis.generation().requested )
            analysis.generation_failed( error.what() );

        report_coverage( out, analysis, verbose );
        throw;
    }

    return report_coverage( out, analysis, verbose );
}

} // namespace

bool run_program( Program program, const ExecConfig &config,
    std::ostream &out, std::ostream &err, bool verbose )
{
    if ( auto trial = try_finite_input( program, config ) )
    {
        const auto &probe = trial->probe;
        if ( verbose )
        {
            out << "Finite input:"
                << " recognized=" << probe.recognized
                << " states=" << probe.states
                << " transitions=" << probe.transitions
                << " instructions=" << probe.instructions
                << " candidate=" << probe.candidate.has_value() << '\n';
        }

        if ( trial->confirmed )
        {
            if ( verbose )
            {
                out << "Finite input: confirmed ("
                    << probe.candidate->inputs.size()
                    << " typed inputs)\n";
            }

            return complete_finite_input( std::move( *trial->probe.candidate ),
                config, out, verbose );
        }
    }

    exec::Executor executor( std::move( program ), config );

    try
    {
        executor.run();
    }
    catch ( const exc::Error & )
    {
        if ( const auto *error = executor.trace_error() )
            err << "warning: incomplete diagnostic trace: " << error << '\n';

        if ( executor.analysis().has_result() )
            report_result( out, err, executor, verbose );

        throw;
    }

    if ( const auto *error = executor.trace_error() )
        err << "warning: incomplete diagnostic trace: " << error << '\n';

    return report_result( out, err, executor, verbose );
}

} // namespace sala::sym
