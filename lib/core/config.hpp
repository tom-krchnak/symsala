#pragma once

#include "analysis/request.hpp"
#include "core/layout.hpp"
#include "core/program.hpp"
#include "search/types.hpp"
#include "smt_be/types.hpp"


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

struct ExecConfig
{
    TargetLayout layout;

    SearchConfig search;
    SolverConfig solver;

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

    if ( config.layout.ptr_bits != program.num_cpu_bits() )
        throw ERROR( "configured layout does not match program pointer width" );

    if ( config.analysis.cover_error_call() && program.entry().name() != "main" )
        throw ERROR( "property entry does not match compiled program entry" );

    return config;
}

} // namespace sala::sym
