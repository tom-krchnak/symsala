#pragma once

#include "framework.hpp"
#include "mem/allocator.hpp"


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
        // The allocator receives an already-concrete extent, not an SMT term.
        mem::AllocRequest request{ .alignment = alignment, .duration = duration,
            .scope = scope, .permissions = permissions };
        auto result = ledger.allocate( layout, request, size );
        SYMSALA_CHECK( std::holds_alternative< Allocation >( result ) );
        return std::get< Allocation >( result );
    }

    void fault( u64 address, u64 extent, mem::AccessKind kind, mem::FaultKind expected ) const
    {
        const auto result = ledger.check_access( address, extent, kind );
        SYMSALA_CHECK( result );
        SYMSALA_CHECK_EQUAL( result->kind, expected );
    }

    void invalid_free( u64 address )
    {
        const auto result = ledger.deallocate( address );
        SYMSALA_CHECK( result );
        SYMSALA_CHECK_EQUAL( result->kind, mem::FaultKind::InvalidFree );
    }

    TargetLayout layout;
    mem::Allocator ledger;
};

} // namespace sala::sym::test
