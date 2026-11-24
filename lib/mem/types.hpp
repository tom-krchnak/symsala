#pragma once

#include "core/types.hpp"
#include "expr/expr.hpp"


namespace sala::sym::mem
{

using ScopeId  = u64;
using ObjectId = u64;

} // namespace sala::sym::mem

namespace sala::sym
{

using Extent = Expr;

enum class StorageDuration
{
    Global,
    Stack,
    Heap,
};

enum class InitialContents
{
    Uninitialized,
    Zero,
    Symbolic,
};

struct Permissions
{
    bool read = true;
    bool write = true;

    bool operator==( const Permissions & ) const = default;
};

struct AllocRequest
{
    Extent size;
    u64 alignment = 1;

    StorageDuration duration = StorageDuration::Heap;
    opt< mem::ScopeId > scope;
    InitialContents contents = InitialContents::Uninitialized;
    Permissions permissions;
};

enum class AccessKind
{
    Read,
    Write,
};

} // namespace sala::sym
