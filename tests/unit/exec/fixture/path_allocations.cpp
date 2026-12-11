#include "exec/fixture/path_allocations.hpp"

#include <cstdlib>
#include <new>


namespace
{

thread_local bool active = false;
thread_local std::size_t remaining = 0;
thread_local sala::sym::test::PathAllocationCounts counts;

} // namespace

void *operator new( std::size_t size )
{
    if ( active )
    {
        if ( remaining == 0 )
        {
            active = false;
            throw std::bad_alloc();
        }

        --remaining;
        ++counts.calls;
        counts.bytes += size;
    }

    if ( auto *memory = std::malloc( size ? size : 1 ) )
        return memory;

    throw std::bad_alloc();
}

void *operator new[]( std::size_t size ) { return ::operator new( size ); }
void operator delete( void *memory ) noexcept { std::free( memory ); }
void operator delete[]( void *memory ) noexcept { std::free( memory ); }
void operator delete( void *memory, std::size_t ) noexcept { std::free( memory ); }
void operator delete[]( void *memory, std::size_t ) noexcept { std::free( memory ); }

namespace sala::sym::test
{

PathAllocationProbe::PathAllocationProbe( std::size_t allowance )
{
    counts = {};
    remaining = allowance;
    active = true;
}

PathAllocationProbe::~PathAllocationProbe()
{
    active = false;
}

PathAllocationCounts PathAllocationProbe::finish() noexcept
{
    active = false;
    return counts;
}

} // namespace sala::sym::test
