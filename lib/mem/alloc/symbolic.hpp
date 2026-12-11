#pragma once

#include "core/layout.hpp"
#include "mem/error.hpp"
#include "mem/types.hpp"
#include "mem/alloc/scope_index.hpp"
#include "utils/expected.hpp"
#include "utils/chunked.hpp"

#include <vector>


namespace sala::sym::mem
{

struct GuardedFault
{
    Expr guard;
    Fault error;
};

struct AllocationAccess
{
    Expr valid;
    std::vector< GuardedFault > faults;
};

struct SymbolicAllocator
{
    struct Allocation
    {
        ObjectId id;
        Expr base;
        Expr size;
        Expr present;
        Expr alive;

        StorageDuration duration;
        opt< ScopeId > scope;
        Permissions permissions;
    };

    struct Placement
    {
        Expr guard;
        ObjectId object;
        Expr base;
    };

    using AllocResult = util::expected< Placement, Error >;

    SymbolicAllocator( Expr::Context &, TargetLayout,
        Expr next_address, ObjectId next_object );

    AllocResult allocate( const AllocRequest & );

    AllocationAccess check_access( const Expr &ptr, u64 extent, AccessKind ) const;
    AllocationAccess check_access( const Expr &ptr, const Expr &extent, AccessKind ) const;

    Expr deallocate( const Expr &ptr );
    void retire_scope( ScopeId );

    void import( Allocation );

    const util::Chunked< Allocation > &allocations() const
    {
        return _allocations;
    }

    const Expr &cursor() const
    {
        return _next_address;
    }

    u64 size() const
    {
        return _allocations.size();
    }

private:

    Expr::Context *_ctx;
    TargetLayout _layout;

    util::Chunked< Allocation > _allocations;
    ScopeIndex _scopes;

    Expr _next_address;
    ObjectId _next_object;


    void check_pointer( const Expr & ) const;
    void append( Allocation );
};

} // namespace sala::sym::mem
