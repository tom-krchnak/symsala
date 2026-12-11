#pragma once

#include "mem/fixture/memory.hpp"


namespace sala::sym::test
{

struct BulkLimitsFixture : MemoryFixture
{
    using MemoryFixture::MemoryFixture;

    static constexpr u64 limit = mem::ByteStorage::max_concrete_bytes;
    static constexpr u64 length = limit + 1;

    Expr allocate_uninitialized( u64 bytes )
    {
        return allocate( bytes, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
    }

    void check_uninitialized( const Expr &address )
    {
        const auto step = memory.load(
            memory.fork( state ), address, load_spec( 1 ) );
        check_fault( {
            .step = step,
            .expected = mem::FaultKind::Uninitialized
        } );
    }

    Expr load_snapshot( const mem::State &snapshot, const Expr &address )
    {
        auto copy = memory.fork( snapshot );
        return accept( copy, memory.load(
            std::move( copy ), address, load_spec( 1 ) ) );
    }

    void check_can_differ( const Expr &first, const Expr &second )
    {
        auto solver = solvers.create();
        solver.add( first != second );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
    }
};

} // namespace sala::sym::test
