#pragma once

#include "search/fixture/search.hpp"
#include "core/config.hpp"


namespace sala::sym::test
{

struct ScoutedFixture : SearchFixture
{
    enum class Entry { Clock, Returning, NoBackEdge, MemoryInput, InternalInput };

    struct Symbol
    {
        const char *name;
        bool scouted;
    };

    explicit ScoutedFixture( Entry shape = Entry::Clock,
        const std::string &scalar_name = "__VERIFIER_nondet_uint" )
    {
        const auto main = function( "main", { 4, 8 } );
        const auto done = block( main );
        const auto target = function( "reach_error" );
        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );

        if ( shape == Entry::MemoryInput )
        {
            const auto input = function( "__VERIFIER_nondet_memory", {}, { 8, 8 } );
            program.function_ref( input ).set_external( true );
            emit( main, 0, Opcode::CALL, "flc", { input, 1, constant( 4, 8 ) } );
        }
        else
        {
            const auto input = function( scalar_name, {}, { 8 } );
            if ( shape == Entry::InternalInput )
                emit( input, 0, Opcode::RET );
            else
                program.function_ref( input ).set_external( true );
            emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        }

        emit( main, 0, Opcode::CALL, "f", { target } );
        if ( shape == Entry::NoBackEdge )
        {
            emit( main, 0, Opcode::JUMP );
            successors( main, 0, { done } );
        }
        else
        {
            emit( main, 0, Opcode::BRANCH, "c", { constant( 0, 1 ) } );
            successors( main, 0, { 0, done } );
        }

        emit( main, done, shape == Entry::Returning ? Opcode::RET : Opcode::HALT );
        goal = { main, 0, 2 };
        unreachable = { main, done, 0 };
    }

    ptr< Searcher > astar() const
    {
        return make_searcher( { search::Strategy::AStar },
            Program( program ), "reach_error", states );
    }

    exec::State &at_goal( u32 id, u64 depth )
    {
        auto &state = pending( id, { goal } );
        state.depth = depth;
        return state;
    }

    exec::State &pending( u32 id, std::initializer_list< ProgramLocation > locations )
    {
        auto &state = states.create( {} );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.id,
            .expected = id
        } );
        for ( const auto loc : locations )
        {
            state.frames.push_back( exec::Frame{
                .loc = loc, .scope = state.new_scope() } );
        }

        return state;
    }

    static void check_next( Searcher &search, exec::State &expected )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = search.take(),
            .expected = expected.id
        } );
    }

    ProgramLocation goal, unreachable;
    ExecStatistics state_statistics;
    exec::StateManager states{ state_statistics };
};

} // namespace sala::sym::test
