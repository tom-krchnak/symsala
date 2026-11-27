#pragma once

#include "framework.hpp"

#include <sstream>


namespace sala::sym::test
{

struct FrameworkFixture
{
    FrameworkFixture()
        : _passed( passed )
        , _failed( failed )
        , _errors( std::cerr.rdbuf( errors.rdbuf() ) )
    {
        passed = 0;
        failed = 0;
    }

    ~FrameworkFixture()
    {
        std::cerr.rdbuf( _errors );
        passed = _passed;
        failed = _failed;
    }

    struct Counts
    {
        unsigned passed;
        unsigned failed;
    };

    void check_counts( Counts expected ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = passed,
            .expected = expected.passed,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = failed,
            .expected = expected.failed,
        } );
    }

    std::ostringstream errors;

private:

    unsigned _passed;
    unsigned _failed;
    std::streambuf *_errors;
};

} // namespace sala::sym::test
