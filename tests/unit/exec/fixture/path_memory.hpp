#pragma once

#include "exec/fixture/path_sharing.hpp"
#include "core/config.hpp"
#include "exec/branch/transitions.hpp"
#include "exec/mem/memory.hpp"


namespace sala::sym::test
{

struct PathMemoryFixture : PathSharingFixture
{
    explicit PathMemoryFixture( u32 bits )
        : PathSharingFixture( 4096 )
        , config{ .layout = { .ptr_bits = bits } }
    {
        state = &states.create( memory.initial() );
        auto allocated = memory.allocate( *state, mem::AllocRequest{
            .size = ctx.bv_val( 16, bits ), .contents = mem::InitialContents::Zero } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocated.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( allocated.front().result.has_value() );

        address = allocated.front().result.value().base;
        state->path_cond = path;
        exec::BranchTransitions branches( states, queries );
        const auto arms = branches.apply( *state, { guard, 0, 1 } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u,
        } );

        for ( const auto &arm : arms )
        {
            SYMSALA_CHECK( !arm.failure );
            SYMSALA_CHECK( arm.state->path_cond.known_feasible() );
        }
    }

    ExecConfig config;
    exec::StateManager states{ _stats.exec };
    exec::MemoryAccess memory{ config, ctx, states, queries };
    exec::State *state;
    Expr address;
};

} // namespace sala::sym::test
