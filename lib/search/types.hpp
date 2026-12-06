#pragma once

#include "core/types.hpp"
#include "core/error.hpp"


namespace sala::sym::search
{

enum class Strategy
{
    DFS,
    AStar,
    ProgressAStar,
    AStar2,
    BFS,
};

inline const char *to_string( Strategy strategy )
{
    switch ( strategy )
    {
        case Strategy::DFS:   return "dfs";
        case Strategy::BFS:   return "bfs";
        case Strategy::AStar: return "astar";
        case Strategy::ProgressAStar: return "progress-astar";
        case Strategy::AStar2: return "astar2";
    }

    UNREACHABLE( "invalid search strategy" );
}

} // namespace sala::sym
