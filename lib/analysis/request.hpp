#pragma once

#include "core/error.hpp"

#include <string>
#include <utility>
#include <variant>
#include <vector>


namespace sala::sym
{

struct Property
{
    enum class Kind
    {
        UnreachCall,
        ValidDeref,
        ValidFree,
        ValidMemtrack,
        ValidMemcleanup,
        NoOverflow,
        DefinedBehavior,
        Termination,
        NoDataRace,

    } kind;

    std::string target;
};

using Verification = std::vector< Property >;


struct Coverage
{
    enum class Kind
    {
        Branches,
        Conditions,
        Statements,
        ErrorCall,

    } kind;

    std::string target;
};

struct AnalysisRequest
{
    AnalysisRequest( Verification verif )
        : _request( std::move( verif ) )
    {}

    AnalysisRequest( Coverage cover )
        : _request( std::move( cover ) )
    {}

    bool is_coverage() const
    {
        return std::holds_alternative< Coverage >( _request );
    }

    const Coverage &coverage() const
    {
        ASSERT( is_coverage() );
        return std::get< Coverage >( _request );
    }

    bool cover_error_call() const
    {
        return is_coverage( Coverage::Kind::ErrorCall );
    }

    bool empty() const
    {
        if ( auto *verif = std::get_if< Verification >( &_request ) )
            return verif->empty();

        return false;
    }

private:

    std::variant< Coverage, Verification > _request;

    bool is_coverage( Coverage::Kind kind ) const
    {
        if ( auto *cover = std::get_if< Coverage >( &_request ) )
            return cover->kind == kind;

        return false;
    }
};

} // namespace sala::sym
