#pragma once

#include "analysis/request.hpp"
#include "core/error.hpp"
#include "core/types.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <istream>
#include <iterator>
#include <string_view>


namespace sala::sym
{

struct PropertyFile
{
    AnalysisRequest load( std::istream &input )
    {
        _verification.clear();
        _coverage.reset();

        return parse( input );
    }

    AnalysisRequest load( const std::string &path )
    {
        std::ifstream input( path );

        return load( input );
    }

private:

    Verification _verification;
    opt< Coverage > _coverage;


    AnalysisRequest parse( std::istream &input )
    {
        std::string line;
        std::size_t line_number = 0;

        while ( std::getline( input, line ) )
        {
            ++line_number;

            auto is_space = []( unsigned char c ) { return std::isspace( c ); };
            std::erase_if( line, is_space );
            if ( line.empty() )
                continue;

            if ( line.starts_with( "CHECK" ) )
            {
                _verification.push_back( parse_check( line, line_number ) );
            }
            else if ( line.starts_with( "COVER(" ) )
            {
                if ( _coverage )
                    throw ERROR( "multiple coverage properties" );

                _coverage = parse_coverage( line, line_number );
            }
            else
                throw ERROR( "invalid property" );
        }

        if ( _coverage && !_verification.empty() )
            throw ERROR( "cannot mix verification and coverage properties" );

        if ( _coverage )
            return AnalysisRequest( std::move( *_coverage ) );

        if ( _verification.empty() )
            throw ERROR( "empty property file" );

        return _verification;
    }

    Property parse_check( std::string_view prop, std::size_t line_number )
    {
        const std::string prefix = "CHECK(init(main()),LTL(";

        using Kind = Property::Kind;
        static constexpr std::pair< const char *, Kind > checks[] =
        {
            { "Gvalid-deref))",      Kind::ValidDeref        },
            { "Gvalid-free))",       Kind::ValidFree         },
            { "Gvalid-memtrack))",   Kind::ValidMemtrack     },
            { "Gvalid-memcleanup))", Kind::ValidMemcleanup   },
            { "G!overflow))",        Kind::NoOverflow        },
            { "Gdef-behavior))",     Kind::DefinedBehavior   },
            { "Fend))",              Kind::Termination       },
            { "G!data-race))",       Kind::NoDataRace        },
        };

        for ( const auto &[ formula, kind ] : checks )
        {
            if ( prop == ( prefix + formula ) )
                return Property{ kind, {} };
        }

        if ( auto name = call_target( prop, prefix + "G!call(", "())))" ) )
            return Property{ Kind::UnreachCall, std::string( *name ) };

        throw ERROR( "unsupported property" );
    }

    Coverage parse_coverage( std::string_view prop, std::size_t line_number )
    {
        const std::string prefix = "COVER(init(main()),FQL(COVEREDGES(@";

        using Kind = Coverage::Kind;
        static constexpr std::pair< const char *, Kind > coverage[] =
        {
            { "DECISIONEDGE)))",     Kind::Branches      },
            { "CONDITIONEDGE)))",    Kind::Conditions    },
            { "BASICBLOCKENTRY)))",  Kind::Statements    },
        };

        for ( const auto &[ formula, goal ] : coverage )
        {
            if ( prop == ( prefix + formula ) )
                return Coverage{ goal, {} };
        }

        if ( auto name = call_target( prop, prefix + "CALL(", "))))" ) )
            return Coverage{ Kind::ErrorCall, std::string( *name ) };

        throw ERROR( "unsupported property" );
    }

    opt< std::string_view > call_target( std::string_view prop,
        std::string_view prefix, std::string_view suffix )
    {
        if ( !prop.starts_with( prefix ) || !prop.ends_with( suffix ) )
            return {};

        const auto size = prefix.size() + suffix.size();
        if ( prop.size() <= size )
            return {};

        const auto letter = []( unsigned char ch )
        {
            return std::isalpha( ch ) || ch == '_';
        };

        const auto valid = [ & ]( unsigned char ch )
        {
            return letter( ch ) || std::isdigit( ch );
        };

        const auto name = prop.substr( prefix.size(), prop.size() - size );
        if ( name.empty() || !letter( name.front() ) )
            return {};

        if ( !std::all_of( name.begin(), name.end(), valid ) )
            return {};

        return name;
    }
};


inline AnalysisRequest parse_property_file( const std::string &path )
{
    return PropertyFile().load( path );
}

} // namespace sala::sym
