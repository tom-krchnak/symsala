#pragma once

#include "analysis/request.hpp"
#include "core/program.hpp"
#include "core/types.hpp"


namespace sala::sym
{

enum class AnalysisResult
{
    Exhausted,
    Covered,
    Incomplete,
};

struct CoverageHit
{
    u32 state;
    u32 target;

    ProgramLocation location;
};

struct Analysis
{
    explicit Analysis( AnalysisRequest request )
        : _request( std::move( request ) )
    {}

    const AnalysisRequest &request() const
    {
        return _request;
    }

    bool has_result() const
    {
        return _result.has_value();
    }

    AnalysisResult result() const
    {
        ASSERT( has_result(), "analysis has no result" );
        return *_result;
    }

    const opt< CoverageHit > &coverage_hit() const
    {
        return _coverage_hit;
    }

    void reset( AnalysisRequest request )
    {
        _request = std::move( request );
        _result.reset();
        _coverage_hit.reset();
    }

    void validate( const ProgramView &program ) const
    {
        if ( !_request.empty() && !_request.cover_error_call() )
            throw UNSUPPORTED( "requested analysis" );

        if ( _request.cover_error_call() && program.entry().name() != "main" )
            throw ERROR( "property entry does not match compiled program entry" );
    }

    bool covers_call( const std::string &name ) const
    {
        return _request.cover_error_call() && _request.coverage().target == name;
    }

    void cover( CoverageHit hit )
    {
        ASSERT( _request.cover_error_call(), "analysis does not request error-call coverage" );
        ASSERT( !_coverage_hit, "coverage was already recorded" );
        _coverage_hit = std::move( hit );
        _result = AnalysisResult::Covered;
    }

    void finish( AnalysisResult result )
    {
        _result = _coverage_hit ? AnalysisResult::Covered : result;
    }

private:

    AnalysisRequest _request;

    opt< AnalysisResult > _result;
    opt< CoverageHit > _coverage_hit;
};

} // namespace sala::sym
