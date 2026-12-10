#pragma once

#include "framework.hpp"
#include "smt_be/z3/simplify_cache.hpp"


namespace sala::sym::test
{

struct SimplifyCacheFixture
{
    z3::context ctx;
    smt::Z3SimplifyCache cache{ ctx };

    void check_rewrite( const z3::expr &term )
    {
        const auto expected = term.simplify();
        SYMSALA_CHECK( z3::eq( cache.rewrite( term ), expected ) );
        SYMSALA_CHECK( z3::eq( cache.rewrite( term ), expected ) );
    }
};

} // namespace sala::sym::test
