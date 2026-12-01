#pragma once

#include "mem/alloc/concrete.hpp"
#include "mem/alloc/symbolic.hpp"

#include <variant>


namespace sala::sym::mem
{

enum class AllocatorKind
{
    Concrete,
    Symbolic,
};

struct Allocator
{
    using Allocation = ConcreteAllocator::Allocation;
    using AllocResult = ConcreteAllocator::AllocResult;

    [[nodiscard]] bool is_concrete() const
    {
        return std::holds_alternative< ConcreteAllocator >( _allocator );
    }

    [[nodiscard]] bool is_symbolic() const
    {
        return std::holds_alternative< SymbolicAllocator >( _allocator );
    }

    [[nodiscard]] AllocatorKind kind() const
    {
        if ( is_concrete() )
            return AllocatorKind::Concrete;
        if ( is_symbolic() )
            return AllocatorKind::Symbolic;

        UNREACHABLE();
    }

    ConcreteAllocator &concrete()
    {
        ASSERT( is_concrete(), "allocator is not concrete" );
        return std::get< ConcreteAllocator >( _allocator );
    }

    const ConcreteAllocator &concrete() const
    {
        ASSERT( is_concrete(), "allocator is not concrete" );
        return std::get< ConcreteAllocator >( _allocator );
    }

    SymbolicAllocator &symbolic()
    {
        ASSERT( is_symbolic(), "allocator is not symbolic" );
        return std::get< SymbolicAllocator >( _allocator );
    }

    const SymbolicAllocator &symbolic() const
    {
        ASSERT( is_symbolic(), "allocator is not symbolic" );
        return std::get< SymbolicAllocator >( _allocator );
    }

    void promote( Expr::Context &, TargetLayout );

    AllocResult allocate( TargetLayout layout,
        const AllocRequest &request, u64 size )
    {
        return concrete().allocate( layout, request, size );
    }

    opt< Allocation > find( u64 address ) const
    {
        return concrete().find( address );
    }

    opt< Fault > check_access( u64 address, u64 extent, AccessKind kind ) const
    {
        return concrete().check_access( address, extent, kind );
    }

    opt< Fault > deallocate( u64 address )
    {
        return concrete().deallocate( address );
    }

    void retire_scope( ScopeId scope )
    {
        switch ( kind() )
        {
            case AllocatorKind::Concrete:
                concrete().retire_scope( scope );
                return;
            case AllocatorKind::Symbolic:
                symbolic().retire_scope( scope );
                return;
        }

        UNREACHABLE();
    }

    u64 size() const
    {
        switch ( kind() )
        {
            case AllocatorKind::Concrete: return concrete().size();
            case AllocatorKind::Symbolic: return symbolic().size();
        }

        UNREACHABLE();
    }

private:

    std::variant< ConcreteAllocator, SymbolicAllocator > _allocator;
};

} // namespace sala::sym::mem
