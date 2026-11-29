#pragma once

#include "mem/fixture/fast_paths.hpp"

#include <vector>


namespace sala::sym::test
{

struct SnapshotFixture : FastPathsFixture
{
    using FastPathsFixture::FastPathsFixture;

    static const mem::Data *root( const mem::State &state )
    {
        return &mem::memory_data( state );
    }

    void check_pages( const mem::SparsePageStorage &pages,
        const std::vector< mem::Byte > &expected )
    {
        for ( u64 i = 0; i < expected.size(); ++i )
        {
            check_same_byte( {
                .actual = pages.read( i ),
                .expected = expected[ i ]
            } );
        }
    }

    void check_under( const Expr &guard, const Expr &actual, const Expr &expected )
    {
        auto solver = solvers.create();
        solver.add( guard );
        solver.add( actual != expected );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::UNSAT
        } );
    }
};

} // namespace sala::sym::test
