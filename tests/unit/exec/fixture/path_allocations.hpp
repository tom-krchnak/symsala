#pragma once

#include <cstddef>
#include <limits>


namespace sala::sym::test
{

struct PathAllocationCounts
{
    std::size_t calls = 0;
    std::size_t bytes = 0;
};

struct PathAllocationProbe
{
    explicit PathAllocationProbe(
        std::size_t allowance = std::numeric_limits< std::size_t >::max() );
    ~PathAllocationProbe();

    PathAllocationProbe( const PathAllocationProbe & ) = delete;
    PathAllocationProbe &operator=( const PathAllocationProbe & ) = delete;

    PathAllocationCounts finish() noexcept;
};

} // namespace sala::sym::test
