#pragma once

#include "core/layout.hpp"
#include "mem/error.hpp"
#include "mem/types.hpp"
#include "mem/alloc/scope_index.hpp"
#include "utils/expected.hpp"

#include "utils/chunked.hpp"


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

    opt< Allocation > find( u64 address ) const;
    opt< Fault > check_access( u64 address, u64 extent, AccessKind kind ) const;

    opt< Fault > deallocate( u64 address );
    void retire_scope( ScopeId scope );

    u64 size() const
    {
        return _allocs.size();
    }

private:

    struct Placement
    {
        u64 base;
        u64 size;
        ScopeId scope;
        StorageDuration duration;
        Permissions permissions;
        bool has_scope;
    };

    util::Chunked< Placement > _allocs;
    util::Chunked< u64 > _retired;
    ScopeIndex _scopes;

    std::size_t find_index( u64 address ) const;
    Allocation describe( std::size_t index ) const;
    bool live( std::size_t index ) const;
    void retire( std::size_t index );

    u64 _next_address = 1;
    ObjectId _next_object = 1;

    friend struct Allocator;
};

} // namespace sala::sym::mem
