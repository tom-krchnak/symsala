#pragma once

#include "exec/fixture/executor.hpp"
#include "exec/fixture/path_allocations.hpp"
#include "search/fixture/search.hpp"

#include <string>


namespace sala::sym::test
{

struct StateLifetimeFixture
{
    explicit StateLifetimeFixture( exec::StateManager::ReleaseObserver observer = {} )
        : states( statistics.exec, std::move( observer ) )
    {}

    void terminal( exec::State &state, exec::Terminal::Error error,
        ProgramLocation location = { 1, 2, 3 } )
    {
        state.terminal = exec::Terminal{ smt.terms().bool_val( true ), location,
            std::move( error ) };
        states.set_status( state, state.terminal->error.is_incomplete()
            ? exec::State::Status::Incomplete : exec::State::Status::Error );
    }

    Statistics statistics;
    smt::Context smt{ smt::ProviderKind::Z3 };
    exec::StateManager states;
};

struct InspectingStateLifetimeFixture : StateLifetimeFixture
{
    InspectingStateLifetimeFixture()
        : StateLifetimeFixture( [ this ]( const exec::State &state )
        {
            SYMSALA_CHECK( state.global_bindings != nullptr );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.frames.size(),
                .expected = 1
            } );
            SYMSALA_CHECK( state.terminal->guard.is_true() );
            snapshot = state;
        } )
    {}

    opt< exec::State > snapshot;
};

struct LiveQueueFixture : SearchFixture
{
    LiveQueueFixture()
    {
        const auto main = function();
        const auto target = function( "reach_error" );
        emit( main, 0, Opcode::NOP );
        emit( main, 0, Opcode::CALL, "f", { target } );
        goal = { main, 0, 1 };
    }

    exec::State &create( u64 depth = 0 )
    {
        auto &state = states.create( {} );
        state.depth = depth;
        state.frames.push_back( exec::Frame{ .loc = goal, .scope = state.new_scope() } );
        return state;
    }

    ProgramLocation goal;
    ExecStatistics state_statistics;
    exec::StateManager states{ state_statistics };
};

struct CompletedPathsFixture : ExecutorFixture
{
    explicit CompletedPathsFixture( u32 branches, u32 bits )
        : ExecutorFixture( bits )
    {
        config.fold_branches = false;
        const auto main = function( "main", { 4, pointer_bytes() } );
        const auto input = function( "__VERIFIER_nondet_uint", {}, { pointer_bytes() } );
        program.function_ref( input ).set_external( true );
        const auto done = block( main );
        emit( main, done, Opcode::RET );
        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );

        u32 current = 0;
        for ( u32 i = 0; i < branches; ++i )
        {
            const auto next = block( main );
            emit( main, current, Opcode::CALL, "fl", { input, 1 } );
            emit( main, current, Opcode::BRANCH, "l", { 0 } );
            auto &source = program.function_ref( main ).basic_block_ref( current );
            source.push_back_successor( done );
            source.push_back_successor( next );
            current = next;
        }
        emit( main, current, Opcode::RET );
    }
};

} // namespace sala::sym::test
