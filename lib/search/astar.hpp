#pragma once

#include "search/best_first.hpp"


namespace sala::sym::search
{

struct AStar final : BestFirst< AStar >
{
    using BestFirst::BestFirst;

    static Distance score( u64 depth, Distance remaining )
    {
        return TargetDistances::add( depth, remaining );
    }
};

} // namespace sala::sym::search
