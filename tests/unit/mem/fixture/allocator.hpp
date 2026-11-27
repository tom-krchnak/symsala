#pragma once

#include "framework.hpp"
#include "mem/alloc/allocator.hpp"


namespace sala::sym::test
{

struct AllocatorFixture
{
    using Allocation = mem::Allocator::Allocation;

    explicit AllocatorFixture( unsigned pointer_bits )
        : layout{ .ptr_bits = pointer_bits }
    {}

    Allocation allocate( u64 size, mem::StorageDuration duration = mem::StorageDuration::Heap,
        opt< mem::ScopeId > scope = {}, u64 alignment = 1, mem::Permissions permissions = {} )
    {
        mem::AllocRequest request{ .alignment = alignment, .duration = duration,
            .scope = scope, .permissions = permissions };
        auto result = ledger.allocate( layout, request, size );

        SYMSALA_CHECK( result.has_value() );

        return result.value();
    }

    struct FaultCheck
    {
        u64 address;
        u64 extent;
        mem::AccessKind kind;
        mem::FaultKind expected;
    };

    void check_fault( FaultCheck request ) const
    {
        const auto result = ledger.check_access( request.address,
            request.extent, request.kind );

        SYMSALA_CHECK( result );
        SYMSALA_CHECK_EQUAL( {
            .actual = result->kind,
            .expected = request.expected,
        } );
    }

    void check_invalid_free( u64 address )
    {
        const auto result = ledger.deallocate( address );

        SYMSALA_CHECK( result );
        SYMSALA_CHECK_EQUAL( {
            .actual = result->kind,
            .expected = mem::FaultKind::InvalidFree,
        } );
    }

    TargetLayout layout;
    mem::Allocator ledger;
};

} // namespace sala::sym::test
