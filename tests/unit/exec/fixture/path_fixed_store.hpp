#pragma once

#include "exec/fixture/query_failure.hpp"
#include "core/config.hpp"
#include "fixture/memory_inspection.hpp"
#include "fixture/helpers.hpp"
#include "fixture/solver.hpp"
#include "mem/fixture/byte.hpp"
#include "exec/mem/memory.hpp"


namespace sala::sym::test
{

struct PathFixedStoreFixture : QueryFailureFixture, MemoryInspection
{
    explicit PathFixedStoreFixture( u32 bits )
        : config{ .layout = { .ptr_bits = bits } }
        , memory( config, ctx, states, queries )
    {
        state = &states.create( memory.initial() );
        state->frames.push_back( exec::Frame{} );
    }

    Expr pointer( u64 value )
    {
        return ctx.bv_val( value, config.layout.ptr_bits );
    }

    Expr address()
    {
        return test::symbolic_pointer( ctx, config.layout );
    }

    Expr allocate( u64 bytes, mem::Permissions permissions = {} )
    {
        const auto outcomes = memory.allocate( *state, {
            .size = pointer( bytes ),
            .contents = mem::InitialContents::Zero,
            .permissions = permissions,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes[ 0 ].result.has_value() );
        return outcomes[ 0 ].result.value().base;
    }

    exec::State &check_single_success( const exec::MemoryOutcomes< Unit > &outcomes )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes[ 0 ].result.has_value() );
        return *outcomes[ 0 ].state;
    }

    mem::StoreSpec spec( const Expr &enable )
    {
        return {
            .access = { .value_bits = 8, .byte_extent = 1, .kind = mem::AccessKind::Write },
            .enable = enable,
        };
    }

    mem::StorageByte byte_at( const exec::State &state, const Expr &address )
    {
        auto image = state.mem;
        return storage( image ).read( address );
    }

    void check_byte( const exec::State &state, ByteComparison comparison )
    {
        test::check_byte( owner.solvers(), comparison, state.path_cond.constraints() );
    }

    void check_possible( const exec::State &state, const Expr &condition )
    {
        auto solver = solver_with_path( owner.solvers(), state.path_cond.constraints() );
        solver.add( condition );
        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );
    }

    ExecConfig config;
    exec::StateManager states{ _stats.exec };
    exec::MemoryAccess memory;
    exec::State *state;
};

} // namespace sala::sym::test
