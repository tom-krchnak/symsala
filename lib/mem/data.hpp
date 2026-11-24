#pragma once

#include "mem/allocator.hpp"
#include "mem/storage/pages.hpp"


namespace sala::sym::mem
{

struct Data
{
    SparsePageStorage storage;
    Allocator allocator;
};

} // namespace sala::sym::mem
