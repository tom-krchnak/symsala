#pragma once

#include "analysis/request.hpp"
#include "core/layout.hpp"
#include "core/program.hpp"
#include "output/config.hpp"
#include "search/types.hpp"
#include "smt_be/types.hpp"
#include "trace/config.hpp"
#include "utils/string.hpp"


namespace sala::sym
{

struct SearchConfig
{
    search::Strategy strategy = search::Strategy::DFS;
};

struct SolverConfig
{
    smt::ProviderKind provider = smt::ProviderKind::Z3;
};

enum class AllocFail
{
    Never,
    MayFail,
};

struct ExecConfig
{
    TargetLayout layout;

    SearchConfig search;
    SolverConfig solver;

    AllocFail alloc_failure = AllocFail::Never;
    bool finite_input = false;
    bool fold_branches = false;

    output::Config output;
    trace::Config trace;

    AnalysisRequest analysis = Verification{};
};


inline const ExecConfig &verify_config(
    const ExecConfig &config, const Program &program )
{
    if ( config.layout.ptr_bits != 32 && config.layout.ptr_bits != 64 )
        throw UNSUPPORTED( "program pointer width: ", config.layout.ptr_bits );

    if ( config.layout.byte_order != ByteOrder::Little )
        throw UNSUPPORTED( "only little-endian layouts are supported" );

    if ( !config.analysis.empty() && !config.analysis.cover_error_call() )
        throw UNSUPPORTED( "requested analysis" );

    const bool uses_astar = config.search.strategy == search::Strategy::AStar
        || config.search.strategy == search::Strategy::ScoutDFS
        || config.search.strategy == search::Strategy::ScoutGreedy
        || config.search.strategy == search::Strategy::AStar2;
    if ( uses_astar )
    {
        if ( !config.analysis.cover_error_call() )
            throw UNSUPPORTED( "A* search requires an error-call coverage" );

        if ( config.analysis.coverage().target.empty() )
            throw UNSUPPORTED( "A* search requires a coverage target" );
    }

    if ( config.alloc_failure != AllocFail::Never
            && config.alloc_failure != AllocFail::MayFail )
        throw UNSUPPORTED( "allocation-failure policy" );

    if ( config.trace.enabled() )
        config.trace.validate();

    const auto &output = config.output;

    if ( output.enabled )
    {
        const auto &dir = output.directory;
        const auto &name = dir.filename();

        if ( dir.string().find( '\0' ) != std::string::npos )
            throw ERROR( "output directory name cannot contain null byte" );

        if ( name.empty() || name == "." || name == ".." )
            throw ERROR( "output directory base must have a filename" );
    }

    if ( output.generate_tests )
    {
        if ( config.alloc_failure == AllocFail::MayFail )
            throw UNSUPPORTED( "allocation-failure choices cannot be replayed in generated tests" );

        if (  !output.enabled )
            throw ERROR( "test generation requires output" );

        if ( !config.analysis.is_coverage() )
            throw ERROR( "test generation requires error-call coverage" );

        if ( output.data_bits != config.layout.ptr_bits )
            throw ERROR( "test generation requires  a matching data model" );

        const auto &target = config.analysis.coverage().target;
        const auto &source = output.source;

        if ( !util::is_valid_identifier( target ) )
            throw ERROR( "invalid error-call target identifier" );

        if ( source.empty() || util::contains( source.string(), '\0' ) )
            throw ERROR( "test generation requires a valid source path" );
    }

    if ( config.layout.ptr_bits != program.num_cpu_bits() )
        throw ERROR( "configured layout does not match program pointer width" );

    if ( config.analysis.cover_error_call() && program.entry().name() != "main" )
        throw ERROR( "property entry does not match compiled program entry" );

    if ( config.output.generate_tests && program.entry().parameters().size() > 1 )
        throw ERROR( "test generation requires main(void)" );

    return config;
}

} // namespace sala::sym
