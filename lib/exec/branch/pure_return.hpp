#pragma once

#include "core/program.hpp"
#include <vector>

namespace sala::sym::exec
{

struct PureReturnAnalysis
{
    struct Shape
    {
        u32 join;
        u32 destination;
        u64 cost;
        std::vector< u32 > order;
        std::vector< u32 > writes;
    };

    explicit PureReturnAnalysis( const Program &program )
        : _program( program )
        , _cache( program.functions().size() )
    {}

    const Shape *find( ProgramLocation );
    opt< u32 > local_object( u32 function, u32 pointer ) const;

  private:

    struct Entry
    {
        bool analyzed = false;
        opt< Shape > shape;
    };

    const Program &_program;
    std::vector< Entry > _cache;

    opt< Shape > recognize( ProgramLocation ) const;
};

} // namespace sala::sym::exec
