#pragma once

#include "exec/fixture/nondet.hpp"


namespace sala::sym::test
{

struct NondetMemoryFixture : NondetFixture
{
    using NondetFixture::NondetFixture;

    u32 memory_function()
    {
        return external( "__VERIFIER_nondet_memory",
            { pointer_bytes(), pointer_bytes() } );
    }

    void check_effect( const exec::InputEvent &event ) const
    {
        SYMSALA_CHECK( !event.type );
        SYMSALA_CHECK( !event.value.valid() );
        SYMSALA_CHECK_EQUAL( {
            .actual = event.width,
            .expected = 0u,
        } );
        SYMSALA_CHECK( event.unsupported.empty() );
        SYMSALA_CHECK( event.memory );
        SYMSALA_CHECK_EQUAL( {
            .actual = event.memory->snapshot.has_storage(),
            .expected = config.output.generate_tests,
        } );
    }
};

} // namespace sala::sym::test
