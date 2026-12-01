#pragma once

#include "core/types.hpp"
#include "core/error.hpp"


namespace sala::sym::search
{

enum class Strategy
{
    DFS,
    AStar,
};

inline const char *to_string( Strategy strategy )
{
    switch ( strategy )
    {
        case Strategy::DFS:   return "dfs";
        case Strategy::AStar: return "astar";
    }

    UNREACHABLE( "invalid search strategy" );
}

} // namespace sala::sym
