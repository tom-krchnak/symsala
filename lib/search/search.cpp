#include "search/search.hpp"

#include "core/config.hpp"
#include "search/astar.hpp"
#include "search/astar2.hpp"
#include "search/bfs.hpp"
#include "search/dfs.hpp"
#include "search/greedy.hpp"
#include "search/scouted.hpp"


namespace sala::sym
{

ptr< Searcher > make_searcher( const SearchConfig &config,
    const Program &program, std::string_view target,
    const exec::StateManager &states )
{
    switch ( config.strategy )
    {
        case search::Strategy::DFS:
        {
            return make_ptr< search::DFS >();
        }
        case search::Strategy::BFS:
        {
            return make_ptr< search::BFS >();
        }
        case search::Strategy::AStar2:
        {
            ASSERT( !target.empty(), "A*2 search requires a target" );
            return make_ptr< search::AStar2 >( program, target );
        }
        case search::Strategy::ScoutDFS:
        {
            ASSERT( !target.empty(), "scouted A* search requires a target" );
            using Policy = search::Scouted< search::AStar, search::DFS >;
            return make_ptr< Policy >( states, search::AStar( program, target ),
                search::DFS{} );
        }
        case search::Strategy::ScoutGreedy:
        {
            ASSERT( !target.empty(), "scouted A* search requires a target" );
            using Policy = search::Scouted< search::AStar, search::Greedy >;
            return make_ptr< Policy >( states, search::AStar( program, target ),
                search::Greedy( program, target ) );
        }
        case search::Strategy::AStar:
        {
            ASSERT( !target.empty(), "A* search requires a target" );
            return make_ptr< search::AStar >( program, target );
        }
    }

    UNREACHABLE();
}

} // namespace sala::sym
