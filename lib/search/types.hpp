#pragma once

#include "core/types.hpp"
#include "core/error.hpp"

#include <array>
#include <string_view>


namespace sala::sym::search
{

enum class Strategy
{
    DFS,
    AStar,
    ScoutDFS,
    ScoutGreedy,
    AStar2,
    BFS,
};

inline constexpr std::array all_strategies =
{
    Strategy::DFS,
    Strategy::BFS,
    Strategy::AStar,
    Strategy::AStar2,
    Strategy::ScoutDFS,
    Strategy::ScoutGreedy,
};

inline const char *to_string( Strategy strategy )
{
    switch ( strategy )
    {
        case Strategy::DFS:   return "dfs";
        case Strategy::BFS:   return "bfs";
        case Strategy::AStar: return "astar";
        case Strategy::ScoutDFS: return "scout:dfs,astar";
        case Strategy::ScoutGreedy: return "scout:greedy,astar";
        case Strategy::AStar2: return "astar2";
    }

    UNREACHABLE( "invalid search strategy" );
}

inline Strategy parse_strategy( std::string_view name )
{
    for ( const auto strategy : all_strategies )
    {
        if ( name == to_string( strategy ) )
            return strategy;
    }

    throw ERROR( "--search expects dfs, bfs, astar, astar2, "
        "scout:dfs,astar, or scout:greedy,astar" );
}

} // namespace sala::sym::search
