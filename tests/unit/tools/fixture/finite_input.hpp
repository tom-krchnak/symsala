#pragma once

#include "exec/fixture/finite_input.hpp"
#include "run.hpp"

#include <sstream>


namespace sala::sym::test
{

struct FiniteInputCliFixture : FiniteInputFixture
{
    explicit FiniteInputCliFixture( u32 bits = 32 ) : FiniteInputFixture( bits )
    {
        generation( "observe" );
        config.search.strategy = search::Strategy::AStar;
    }

    void use_executor()
    {
        config.trace.file = files.path / "trace.jsonl";
    }

    bool run( bool verbose = false )
    {
        return run_program( Program( program ), config, out, err, verbose );
    }

    std::ostringstream out, err;
};

} // namespace sala::sym::test
