#pragma once
#include "core/program.hpp"
#include <vector>

namespace sala::sym::exec
{
struct EnumFoldAnalysis
{
    struct Read
    {
        u32 pointer;
        u64 bytes;
        u32 instruction;
    };

    struct Shape
    {
        u32 source, destination, join;
        u64 cost;
        std::vector< u32 > constants, skipped;
        std::vector< Read > reads;
    };

    explicit EnumFoldAnalysis( const Program &p )
        : program( p )
        , cache( p.functions().size() )
    {}

    const Shape *find( ProgramLocation );

private:

    struct Entry
    {
        bool analyzed = false;
        opt< Shape > shape;
    };

    const Program &program;
    std::vector< Entry > cache;

    opt< Shape > recognize( u32 ) const;
};
} // namespace sala::sym::exec
