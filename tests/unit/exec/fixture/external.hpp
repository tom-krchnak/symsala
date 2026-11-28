#pragma once

#include "exec/fixture/allocation.hpp"


namespace sala::sym::test
{

struct ExternalFixture : AllocationFixture
{
    using AllocationFixture::AllocationFixture;

    u32 external( const std::string &name, std::initializer_list< u64 > params = {} )
    {
        const auto id = function( name, {}, params );
        program.function_ref( id ).set_external( true );
        return id;
    }

    struct StopCheck
    {
        exec::State::Status expected;
    };

    void check_stopped( StopCheck request ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = executor->num_states(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = state().status(),
            .expected = request.expected,
        } );
        SYMSALA_CHECK( !state().terminal );
    }
};

} // namespace sala::sym::test
