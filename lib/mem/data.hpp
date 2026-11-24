#pragma once

#include "mem/alloc/allocator.hpp"
#include "mem/storage/bytes.hpp"


namespace sala::sym::mem
{

struct Data
{
    Data( Expr::Context &ctx, TargetLayout layout )
        : storage( ctx, layout )
    {}

    ByteStorage storage;
    Allocator allocator;
};

} // namespace sala::sym::mem
