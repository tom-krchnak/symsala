#include "search/search.hpp"

#include "core/config.hpp"
#include "search/dfs.hpp"


namespace sala::sym
{

ptr< Searcher > make_searcher( const SearchConfig &config )
{
    switch ( config.strategy )
    {
        case search::Strategy::DFS:
            return make_ptr< search::DFS >();
    }

    UNREACHABLE();
}

} // namespace sala::sym
