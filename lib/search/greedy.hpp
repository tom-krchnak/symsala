#pragma once

#include "search/best_first.hpp"


namespace sala::sym::search
{

struct Greedy final : BestFirst< Greedy >
{
    using BestFirst::BestFirst;

    static Distance score( u64, Distance remaining )
    {
        return remaining;
    }
};

} // namespace sala::sym::search
