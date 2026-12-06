#pragma once

#include "search/fixture/search.hpp"
#include "search/astar2.hpp"


namespace sala::sym::test
{

struct AStar2Fixture : SearchFixture
{
    ProgramLocation root, left, right, far, continuation, interior;

    AStar2Fixture()
    {
        const auto main = function();
        const auto a = block( main ), b = block( main );
        const auto goal = function( "mark" );
        const auto helper = function( "helper" );
        const auto other = function( "other" );
        const auto external = function( "external" );
        program.function_ref( external ).set_external( true );
        emit( main, 0, Opcode::BRANCH, "c", { constant( 0, 1 ) } );
        successors( main, 0, { a, b } );
        for ( auto arm : { a, b } )
        {
            emit( main, arm, Opcode::NOP );
            emit( main, arm, Opcode::CALL, "f", { goal } );
        }
        emit( helper, 0, Opcode::CALL, "f", { external } );
        emit( helper, 0, Opcode::CALL, "f", { external } );
        emit( helper, 0, Opcode::CALL, "f", { goal } );
        emit( other, 0, Opcode::NOP );
        emit( other, 0, Opcode::NOP );
        emit( other, 0, Opcode::CALL, "f", { goal } );

        root = { main, 0, 0 };
        left = { main, a, 0 };             // h=1, observed branch target
        right = { main, b, 0 };            // h=1, different observation
        far = { other, 0, 0 };             // h=2, function entry
        continuation = { helper, 0, 1 };   // h=1, observable after CALL
        interior = { main, a, 1 };         // h=0, ordinary unobserved fall-through
    }

    search::AStar2 scheduler() const { return { Program( program ), "mark" }; }

    static void publish( Searcher &search, exec::State &state )
    {
        exec::State *child[] = { &state };
        search.update( state, child );
    }

    static void step( Searcher &search, exec::State &state, ProgramLocation location )
    {
        state.frame().loc = location;
        publish( search, state );
        SYMSALA_CHECK( &search.take() == &state );
    }
};

} // namespace sala::sym::test
