#pragma once

#include "exec/fixture/external_step.hpp"
#include "exec/external/call.hpp"


namespace sala::sym::test
{

struct ExternalCallFixture : ExternalStepFixture
{
    using ExternalStepFixture::ExternalStepFixture;

    exec::external::CallOutcomes invoke( const std::string &name,
        std::vector< Expr > arguments, exec::external::InputPolicy inputs = {} )
    {
        auto &function = program.push_back_function( name );
        function.set_external( true );
        const auto count = name == "printf" ? 2 : arguments.size();
        for ( u64 i = 0; i < count; ++i )
            function.push_back_parameter().set_num_bytes( arguments[ i ].width() / 8 );

        invocation = { function.index(), std::move( arguments ) };
        return exec::external::call( *state, function, invocation, memory, inputs );
    }

    const exec::eval::GuardedError &error( const exec::external::CallOutcome &outcome )
    {
        SYMSALA_CHECK( std::holds_alternative< exec::eval::GuardedError >( outcome.result ) );
        return std::get< exec::eval::GuardedError >( outcome.result );
    }

    void advanced( const exec::external::CallOutcomes &outcomes )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( std::holds_alternative< exec::eval::Advance >( outcomes[ 0 ].result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes[ 0 ].state,
            .expected = state,
        } );
        check_unhandled( *state );
    }

    sala::Program program;
    exec::eval::Call invocation;
};

} // namespace sala::sym::test
