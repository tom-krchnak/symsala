#pragma once

#include "framework.hpp"
#include "smt_be/z3/array_reader.hpp"


namespace sala::sym::test
{

struct ArrayReaderFixture
{
    void check( const z3::expr &array, const z3::expr &index )
    {
        const auto actual = reader.select( array, index ).simplify();
        const auto expected = z3::select( array, index ).simplify();
        z3::solver solver( ctx );
        solver.add( actual != expected );
        SYMSALA_CHECK( solver.check() == z3::unsat );
    }

    z3::context ctx;
    smt::Z3ArrayReader reader{ ctx };
};

} // namespace sala::sym::test
