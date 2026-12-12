#include "fixture/combinations.hpp"
#include "fixture/scouted.hpp"
#include "search/astar.hpp"
#include "search/bfs.hpp"
#include "search/dfs.hpp"
#include "search/scouted.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( entry_shape )
{
    using Entry = ScoutedFixture::Entry;
    const std::array shapes = { Entry::Clock, Entry::Returning,
        Entry::NoBackEdge, Entry::MemoryInput, Entry::InternalInput };
    for_subtests( combinations( shapes, search::all_strategies ),
        [ & ]( Entry shape, search::Strategy strategy )
    {
        ScoutedFixture f( shape );
        auto search = f.make( strategy );
        auto &first = f.at_goal( 0, 10 );
        auto &second = f.at_goal( 1, 0 );
        search->start( first );
        f.check_next( *search, first );

        exec::State *split[] = { &first, &second };
        search->update( first, split );

        f.check_next( *search, strategy == search::Strategy::AStar ? second : first );
    } );
}

SYMSALA_TEST( scout_modes_choose_distinct_first_policies )
{
    for_subtests( combinations( search::all_strategies ),
        [ & ]( search::Strategy strategy )
    {
        ScoutedFixture f;
        auto search = f.make( strategy );
        auto &root = f.at_goal( 0, 0 );
        auto &far = f.pending( 1, { { f.goal.func, 0, 0 } } );
        auto &deep = f.at_goal( 2, 20 );
        exec::State *split[] = { &far, &deep };

        search->start( root );
        f.check_next( *search, root );
        search->update( root, split );
        const bool heuristic_first = strategy == search::Strategy::ScoutGreedy
            || strategy == search::Strategy::AStar2;
        f.check_next( *search, heuristic_first ? deep : far );
    } );
}

SYMSALA_TEST( frontier_handoff )
{
    using Policy = search::Scouted< search::AStar, search::DFS, 75, 3, DispatchClock >;
    const std::array time_limits = { false, true };
    for_subtests( combinations( time_limits ),
        [ & ]( bool expire_by_time )
    {
        ScoutedFixture f;
        Policy search( f.states, search::AStar( Program( f.program ), "reach_error" ), {} );
        auto &root = f.at_goal( 0, 0 );
        auto &held = f.at_goal( 1, 4 );
        auto &first = f.at_goal( 2, 90 );
        auto &sibling = f.at_goal( 3, 4 );
        auto &next = f.at_goal( 4, 4 );
        exec::State *old[] = { &held };
        exec::State *split[] = { &first, &sibling };
        exec::State *step[] = { &next };

        DispatchClock::time = {};
        search.start( root );
        f.check_next( search, root );
        search.update( root, old );
        search.update( root, split );
        DispatchClock::time += std::chrono::milliseconds( 74'999 );
        f.check_next( search, first );
        search.update( first, step );

        if ( expire_by_time )
            DispatchClock::time += std::chrono::milliseconds( 1 );
        else
        {
            f.check_next( search, next );
            search.update( next, step );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = search.size(),
            .expected = 3u
        } );

        // Handoff preserves pending publication order when A* scores tie.
        f.check_next( search, held );
        f.check_next( search, sibling );
        f.check_next( search, next );
        SYMSALA_CHECK( search.empty() );

        search.update( root, split );
        f.check_next( search, sibling );  // A* remains active: no second scout window.

        search.start( root );  // Discard the old primary frontier, too.
        f.check_next( search, root );
        search.update( root, split );
        f.check_next( search, first );
        search.start( root );
        f.check_next( search, root );
        SYMSALA_CHECK( search.empty() );
    } );
}

SYMSALA_TEST( bfs_scout_with_dfs_primary )
{
    using Policy = search::Scouted< search::DFS, search::BFS, 10, 3, DispatchClock >;
    ScoutedFixture f;
    Policy search( f.states, {}, {} );
    auto &root = f.at_goal( 0, 0 );
    auto &first = f.at_goal( 1, 0 );
    auto &second = f.at_goal( 2, 0 );
    auto &third = f.at_goal( 3, 0 );
    auto &child = f.at_goal( 4, 0 );
    exec::State *split[] = { &first, &second, &third };
    exec::State *step[] = { &child };

    DispatchClock::time = {};
    search.start( root );
    f.check_next( search, root );
    search.update( root, split );
    f.check_next( search, first );
    search.update( first, step );
    f.check_next( search, second );  // FIFO scout before handoff.
    f.check_next( search, child );   // LIFO primary after handoff.
    f.check_next( search, third );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( handoff_to_empty_primary )
{
    ScoutedFixture f;
    search::Scouted< search::BFS, search::DFS, 75, 1 > search( f.states, {}, {} );
    auto &root = f.at_goal( 0, 0 );
    auto &first = f.at_goal( 1, 0 );
    auto &second = f.at_goal( 2, 0 );
    exec::State *split[] = { &first, &second };

    search.start( root );
    f.check_next( search, root );
    search.update( root, split );
    SYMSALA_CHECK( !search.empty() );

    f.check_next( search, second );
    f.check_next( search, first );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( zero_budget_uses_primary_immediately )
{
    ScoutedFixture f;
    search::Scouted< search::BFS, search::DFS, 75, 0 > search( f.states, {}, {} );
    auto &root = f.at_goal( 0, 0 );
    auto &first = f.at_goal( 1, 0 );
    auto &second = f.at_goal( 2, 0 );
    exec::State *split[] = { &first, &second };

    search.start( root );
    f.check_next( search, root );
    search.update( root, split );
    f.check_next( search, first );
    f.check_next( search, second );
    SYMSALA_CHECK( search.empty() );
}

} // namespace sala::sym::test
