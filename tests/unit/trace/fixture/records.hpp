#pragma once

#include "framework.hpp"

#include <boost/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>


namespace sala::sym::test
{

using TraceRecords = std::vector< boost::json::object >;

inline TraceRecords trace_records( const std::filesystem::path &path )
{
    std::ifstream input( path );
    SYMSALA_CHECK( input.good() );
    TraceRecords records;

    std::string line;
    while ( std::getline( input, line ) )
        records.push_back( boost::json::parse( line ).as_object() );

    SYMSALA_CHECK( !records.empty() );
    for ( u64 i = 0; i < records.size(); ++i )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = records[ i ].at( "seq" ).as_string(),
            .expected = std::to_string( i + 1 ),
        } );
    }

    return records;
}

inline bool trace_type( const boost::json::object &record, std::string_view type )
{
    const auto &text = record.at( "type" ).as_string();
    return std::string_view( text.data(), text.size() ) == type;
}

inline u64 trace_count( const TraceRecords &records, std::string_view type )
{
    return std::count_if( records.begin(), records.end(),
        [ & ]( const auto &record ) { return trace_type( record, type ); } );
}

} // namespace sala::sym::test
