#pragma once

#include "mem/fixture/symbolic_allocator.hpp"


namespace sala::sym::test
{

struct SymbolicPointerFixture : SymbolicAllocatorFixture
{
    using SymbolicAllocatorFixture::SymbolicAllocatorFixture;

    Expr address()
    {
        auto width = ctx.bv_sort( memory.layout().ptr_bits );
        return ctx.fresh( "address", width );
    }

    Expr inside( const Expr &pointer, const Expr &base, u64 bytes )
    {
        return uge( pointer, base )
            && ult( pointer, offset( base, bytes ) );
    }

    Expr peek( const mem::State &source, const Expr &pointer, u64 bytes )
    {
        auto copy = memory.fork( source );
        auto step = memory.load( std::move( copy ), pointer, load_spec( bytes ) );
        return MemoryFixture::accept( copy, std::move( step ) );
    }

    Expr protected_object( u64 bytes, mem::Permissions permissions )
    {
        mem::AllocRequest request
        {
            .size = pointer( bytes ),
            .contents = mem::InitialContents::Zero,
            .permissions = permissions
        };

        auto step = memory.allocate( memory.fork( state ), std::move( request ) );
        return MemoryFixture::accept( state, std::move( step ) ).base;
    }
};

} // namespace sala::sym::test
