#include "search/search.hpp"

#include "core/config.hpp"
#include "search/astar2.hpp"
#include "search/bfs.hpp"
#include "search/dfs.hpp"
#include "search/progress_astar.hpp"


namespace sala::sym
{

ptr< Searcher > make_searcher( const SearchConfig &config,
    const Program &program, std::string_view target )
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
        case search::Strategy::ProgressAStar:
        {
            ASSERT( !target.empty(), "progress A* search requires a target" );
            return make_ptr< search::ProgressAStar<> >( program, target );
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
