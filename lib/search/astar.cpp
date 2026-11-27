#include "search/astar.hpp"

#include <algorithm>


namespace sala::sym::search
{

TargetDistances::Distance AStar::distance( const exec::State &state ) const
{
    using TD = TargetDistances;

    auto best = TD::infinity;
    TD::Distance ret = 0;
    bool top = true;

    const auto &frames = state.frames;

    for ( auto frame = frames.rbegin(); frame != frames.rend(); ++frame )
    {
        auto loc = frame->loc;
        if ( !top )
        {
            if ( loc.instr == std::numeric_limits< u32 >::max() )
                return best;

            ++loc.instr;
        }

        top = false;
        best = std::min( best, TD::add( ret, _distances.distance( loc ) ) );
        ret = TD::add( ret, _distances.return_distance( loc ) );
    }

    const auto func = frames.front().loc.func;
    if ( !frames.empty() && _distances.is_initializer( func ) )
        best = std::min( best, TD::add( ret, _distances.entry_distance() ) );

    return best;
}

} // namespace sala::sym::search
