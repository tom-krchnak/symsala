#pragma once

#include "mem/fixture/symbolic_allocator.hpp"


namespace sala::sym::test
{

struct SymbolicPointerFixture : SymbolicAllocatorFixture
{
    using SymbolicAllocatorFixture::SymbolicAllocatorFixture;

    Expr address()
    {
        return symbolic_pointer();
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

};

} // namespace sala::sym::test
