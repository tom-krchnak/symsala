#pragma once

#include "core/layout.hpp"
#include "mem/error.hpp"
#include "mem/types.hpp"
#include "utils/expected.hpp"

#include <vector>


namespace sala::sym::mem
{

struct ConcreteAllocator
{
    struct Allocation
    {
        ObjectId id;

        u64 base;
        u64 size;

        StorageDuration duration;
        opt< ScopeId > scope;
        Permissions permissions;

        bool live = true;
    };

    using AllocResult = util::expected< Allocation, Error >;

    AllocResult allocate( TargetLayout layout,
        const AllocRequest &request, u64 size );

    const Allocation *find( u64 address ) const;
    opt< Fault > check_access( u64 address, u64 extent, AccessKind kind ) const;

    opt< Fault > deallocate( u64 address );
    void retire_scope( ScopeId scope );

    u64 size() const
    {
        return _allocs.size();
    }

private:

    std::vector< Allocation > _allocs;

    u64 _next_address = 1;
    ObjectId _next_object = 1;

    friend struct Allocator;
};

} // namespace sala::sym::mem
