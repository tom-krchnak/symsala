#pragma once

#include "exec/fixture/stack.hpp"

#include <vector>


namespace sala::sym::test
{

struct FrameMemoryFixture : StackEvaluatorFixture
{
    FrameMemoryFixture( u32 bits, u32 history )
        : StackEvaluatorFixture( bits )
    {
        addresses.reserve( history );
        for ( u32 i = 0; i < history; ++i )
        {
            const auto scope = state->new_scope();
            addresses.push_back( memory->allocate( *state, mem::AllocRequest{
                .size = ctx.bv_val( 1, bits ),
                .duration = mem::StorageDuration::Stack,
                .scope = scope,
                .contents = mem::InitialContents::Zero } ) );
            state->frame().dynamic_scopes.push_back( scope );
            const auto token = state->new_stack_token( config.layout.max() );
            SYMSALA_CHECK( token.has_value() );
            state->frame().checkpoints.push_back( {
                *token, state->frame().dynamic_scopes.size() } );
        }
    }

    Expr token( const exec::State &source, u32 checkpoint )
    {
        return ctx.bv_val( source.frame().checkpoints[ checkpoint ].token,
            config.layout.ptr_bits );
    }

    void check_prefix( const exec::State &source, u32 retained )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = source.frame().dynamic_scopes.size(),
            .expected = retained
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = source.frame().checkpoints.size(),
            .expected = retained
        } );

        const auto &ledger = allocator( source );
        for ( u32 i = 0; i < addresses.size(); ++i )
        {
            const auto address = addresses[ i ].numeral_u64();
            SYMSALA_CHECK( address.has_value() );

            const auto object = ledger.find( *address );
            SYMSALA_CHECK( object.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->live,
                .expected = i < retained
            } );
        }

        const auto address = source.frame().locals()[ 0 ].numeral_u64();
        SYMSALA_CHECK( address.has_value() );

        const auto local = ledger.find( *address );
        SYMSALA_CHECK( local.has_value() );
        SYMSALA_CHECK( local->live );
    }

    std::vector< Expr > addresses;
};

} // namespace sala::sym::test
