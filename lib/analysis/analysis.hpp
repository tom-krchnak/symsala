#pragma once

#include "analysis/request.hpp"
#include "analysis/test_case.hpp"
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

inline const char *to_string( AnalysisResult result )
{
    switch ( result )
    {
        case AnalysisResult::Exhausted:  return "exhausted";
        case AnalysisResult::Covered:    return "covered";
        case AnalysisResult::Incomplete: return "incomplete";
    }

    UNREACHABLE( "invalid analysis result" );
}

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

    const GenerationResult &generation() const
    {
        return _generation;
    }

    const GeneratedTest &generated( ConcreteTestCase test )
    {
        ASSERT( _generation.requested, "test generation was not requested" );

        _generation.tests.push_back( { std::move( test ), {} } );
        return _generation.tests.back();
    }

    void published( std::string filename )
    {
        ASSERT( !filename.empty() && !_generation.tests.empty()
            && _generation.tests.back().filename.empty() );

        _generation.tests.back().filename = std::move( filename );
    }

    void generation_failed( std::string reason )
    {
        if ( !_generation.failure )
            _generation.failure = std::move( reason );
    }

    void reset( AnalysisRequest request, bool generate_tests = false )
    {
        _request = std::move( request );
        _result.reset();
        _coverage_hit.reset();
        _generation = {};
        _generation.requested = generate_tests;
    }

    bool covers_call( const std::string &name ) const
    {
        return _request.cover_error_call()
            && _request.coverage().target == name;
    }

    void cover( CoverageHit hit )
    {
        ASSERT( _request.is_coverage(), "analysis does not request coverage" );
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
    GenerationResult _generation;
};

} // namespace sala::sym
