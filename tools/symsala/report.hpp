#pragma once

#include "analysis/analysis.hpp"
#include "exec/exec.hpp"

#include <ostream>


namespace sala::sym
{

inline void report_statistics( std::ostream &out, const Statistics &stats )
{
    if constexpr ( !Statistics::enabled )
        return;

    out << "Statistics:\n";
    out << "  exec:\n";
    out << "    states: " << stats.exec.states << '\n';
    out << "    running: " << stats.exec.running << '\n';
    out << "    completed: " << stats.exec.completed << '\n';
    out << "    aborted: " << stats.exec.aborted << '\n';
    out << "    covered: " << stats.exec.covered << '\n';
    out << "    infeasible: " << stats.exec.infeasible << '\n';
    out << "    errors: " << stats.exec.errors << '\n';
    out << "    incomplete: " << stats.exec.incomplete << '\n';
    out << "    forks: " << stats.exec.forks << '\n';
    out << "    max pending states: " << stats.exec.max_pending_states << '\n';
    out << "  eval:\n";
    out << "    instructions: " << stats.eval.instructions << '\n';
    out << "  solver:\n";
    out << "    queries: " << stats.solver.queries << '\n';
    out << "    sat: " << stats.solver.sat << '\n';
    out << "    unsat: " << stats.solver.unsat << '\n';
    out << "    unknown: " << stats.solver.unknown << '\n';
    out << "    timeouts: " << stats.solver.timeouts << '\n';
    out << "    unsupported: " << stats.solver.unsupported << '\n';
    out << "    failures: " << stats.solver.failures << '\n';
    out << "    time (ns): " << stats.solver.time_ns << '\n';
}

inline bool report_coverage( std::ostream &out, const Analysis &analysis,
    bool verbose = false )
{
    const auto &request = analysis.request();
    ASSERT( request.cover_error_call(), "coverage report requires error-call coverage" );

    const auto result = analysis.result();
    const bool covered = result == AnalysisResult::Covered;
    const bool incomplete = result == AnalysisResult::Incomplete;

    if ( covered )
        out << "COVERED(error-call)\n";
    else if ( incomplete )
        out << "UNKNOWN(error-call)\n";
    else
        out << "NOT_COVERED(error-call)\n";

    if ( !verbose )
        return !analysis.generation().failure;

    out << "Property: error-call coverage\n";
    out << "Target: " << request.coverage().target << '\n';
    const auto &generation = analysis.generation();
    if ( !generation.requested )
        out << "Test generated: no\n";
    else
    {
        std::size_t written = 0;
        for ( const auto &test : generation.tests )
            written += !test.filename.empty();
        out << "Tests generated: " << generation.tests.size() << '\n';
        out << "Tests written: " << written << '\n';
        if ( generation.failure )
            out << "Generation failure: " << *generation.failure << '\n';
    }

    if ( const auto &hit = analysis.coverage_hit() )
    {
        out << "Hit (state " << hit->state << "):\n";
        out << "  function " << hit->location.func << "\n";
        out << "  block " << hit->location.block << "\n";
        out << "  instruction " << hit->location.instr << "\n";
    }

    return !analysis.generation().failure;
}

inline bool report_result( std::ostream &out, std::ostream &err,
    const exec::Executor &executor, bool verbose = false )
{
    const auto &analysis = executor.analysis();
    const auto &request = analysis.request();

    const auto result = analysis.result();
    bool success = result != exec::RunResult::Incomplete;

    for ( u64 i = 0; i < executor.num_states(); ++i )
    {
        const auto &terminal = executor.state( i ).terminal;
        if ( !terminal )
            continue;

        err << "Error: " << terminal->error.reason() << '\n';

        success = false;
    }

    if ( request.cover_error_call() )
    {
        const bool generation_ok = report_coverage( out, analysis, verbose );
        if ( verbose )
            report_statistics( out, executor.statistics() );

        return generation_ok;
    }

    out << "Execution: " << ( result == exec::RunResult::Incomplete
        ? "incomplete" : success ? "completed" : "failed" ) << '\n';

    if ( verbose )
        report_statistics( out, executor.statistics() );

    return success;
}

} // namespace sala::sym
