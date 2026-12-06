#pragma once

#include "core/program.hpp"

#include <limits>
#include <string_view>
#include <vector>


namespace sala::sym::exec { struct State; }

namespace sala::sym::search
{

struct TargetDistances
{
    using Distance = u64;
    static constexpr Distance infinity = std::numeric_limits< Distance >::max();

    TargetDistances( const Program &, std::string_view target );

    Distance distance( ProgramLocation ) const;
    Distance return_distance( ProgramLocation ) const;
    Distance stack_distance( const exec::State & ) const;

    u64 instr_id( ProgramLocation ) const;
    u64 instruction_count() const { return _distances.size(); }

    Distance entry_distance() const
    {
        return distance( { _entry, 0, 0 } );
    }

    bool is_initializer( u32 function ) const
    {
        return function == _initializer;
    }

    static Distance add( Distance a, Distance b )
    {
        return b > infinity - a ? infinity : a + b;
    }

private:

    struct Builder;

    u32 _entry;
    u32 _initializer;

    struct Distances
    {
        Distance target = infinity;
        Distance returning = infinity;
    };

    std::vector< u64 > _function_offsets;
    std::vector< u64 > _block_offsets;
    std::vector< Distances > _distances;
};

} // namespace sala::sym::search
