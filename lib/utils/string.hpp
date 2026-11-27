#pragma once

#include <algorithm>
#include <cctype>
#include <string_view>


namespace sala::sym::util
{

inline bool is_valid_identifier( std::string_view str )
{
    if ( str.empty() )
        return false;

    const auto first = []( unsigned char c )
    {
        return std::isalpha( c ) || c == '_';
    };

    const auto rest = [ & ]( unsigned char c )
    {
        return first( c ) || std::isdigit( c );
    };

    return !str.empty() && first( str.front() )
        && std::all_of( str.begin() + 1, str.end(), rest );
}

inline bool contains( std::string_view str, std::string_view sub )
{
    return str.find( sub ) != str.npos;
}

inline bool contains( std::string_view str, char sub )
{
    return str.find( sub ) != str.npos;
}

} // namespace sala::sym::util
