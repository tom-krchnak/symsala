#include "search/astar.hpp"


namespace sala::sym::search
{

TargetDistances::Distance AStar::distance( const exec::State &state ) const
{
    return _distances.stack_distance( state );
}

} // namespace sala::sym::search
