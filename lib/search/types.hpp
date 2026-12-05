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
};

inline const char *to_string( Strategy strategy )
{
    switch ( strategy )
    {
        case Strategy::DFS:   return "dfs";
        case Strategy::AStar: return "astar";
        case Strategy::ProgressAStar: return "progress-astar";
    }

    UNREACHABLE( "invalid search strategy" );
}

} // namespace sala::sym
