#pragma once

#include "options.hpp"

#include <initializer_list>
#include <vector>


namespace sala::sym::test
{

inline Options options( std::initializer_list< const char * > arguments )
{
    std::vector< std::string > storage{ "symsala" };
    for ( const auto *argument : arguments )
        storage.emplace_back( argument );

    std::vector< char * > argv;
    for ( auto &argument : storage )
        argv.push_back( argument.data() );

    return parse_options( static_cast< int >( argv.size() ), argv.data() );
}

} // namespace sala::sym::test
