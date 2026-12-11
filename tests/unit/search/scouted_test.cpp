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

    for_subtests( combinations( shapes ),
        [ & ]( Entry shape )
    {
        ScoutedFixture f( shape );
        auto search = f.astar();
        auto &first = f.at_goal( 0, 10 );
        auto &second = f.at_goal( 1, 0 );
        search->start( first );
        f.check_next( *search, first );

        exec::State *split[] = { &first, &second };
        search->update( first, split );

        // DFS takes the first successor; plain A* takes the shallower one.
        f.check_next( *search, shape == Entry::Clock ? first : second );
    } );
}

SYMSALA_TEST( competing_fork )
{
    ScoutedFixture f;
    auto search = f.astar();
    auto &held = f.at_goal( 0, 0 );
    auto &deep = f.at_goal( 1, 20 );
    auto &shallow = f.at_goal( 2, 1 );
    auto &first = f.at_goal( 3, 40 );
    auto &dead = f.pending( 4, { f.unreachable } );
    exec::State *single[] = { &deep };
    exec::State *mixed[] = { &dead, &shallow };
    exec::State *split[] = { &first, &shallow };

    search->start( held );
    search->update( held, single );
    f.check_next( *search, held );
    search->update( held, mixed );
    f.check_next( *search, shallow );

    search->update( shallow, split );
    f.check_next( *search, first );
    f.check_next( *search, shallow );
    // DFS exhausted; the old A* heap is still there.
    f.check_next( *search, deep );
    search->update( deep, split );
    f.check_next( *search, shallow );  // No second window.
    f.check_next( *search, first );
    f.check_next( *search, dead );
    SYMSALA_CHECK( search->empty() );
}

SYMSALA_TEST( frontier_handoff )
{
    using Policy = search::Scouted< search::AStar, search::DFS, 3, 2, DispatchClock >;
    const std::array time_limits = { false, true };
    for_subtests( combinations( time_limits ),
        [ & ]( bool expire_by_time )
    {
        ScoutedFixture f;
        Policy search( f.states, search::AStar( Program( f.program ), "reach_error" ), {},
            []( const auto &, view< exec::State * > children )
                { return children.size() == 2; } );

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
        // Waiting costs no scout time.
        DispatchClock::time += std::chrono::seconds( 100 );
        search.update( root, split );
        DispatchClock::time += std::chrono::milliseconds( 2'999 );
        f.check_next( search, first );
        search.update( first, step );
        if ( expire_by_time )
            DispatchClock::time += std::chrono::milliseconds( 1 );
        else
        {
            // Second and last DFS selection.
            f.check_next( search, next );
            search.update( next, step );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = search.size(),
            .expected = 3u
        } );

        // Scores tie: the old A* ticket wins, then DFS publication order.
        f.check_next( search, held );
        f.check_next( search, sibling );
        f.check_next( search, next );
        SYMSALA_CHECK( search.empty() );

        search.start( root );
        f.check_next( search, root );
        search.update( root, old );
        search.update( root, split );
        f.check_next( search, first );  // A new execution gets a new window.
        search.start( root );           // Restart with both frontiers nonempty.
        f.check_next( search, root );
        SYMSALA_CHECK( search.empty() );
    } );
}

SYMSALA_TEST( bfs_scout_with_dfs_primary )
{
    using Policy = search::Scouted< search::DFS, search::BFS, 10, 2, DispatchClock >;
    ScoutedFixture f;
    Policy search( f.states, {}, {},
        []( const auto &, view< exec::State * > children )
            { return children.size() == 3; } );

    auto &root = f.at_goal( 0, 0 );
    auto &held = f.at_goal( 1, 0 );
    auto &first = f.at_goal( 2, 0 );
    auto &second = f.at_goal( 3, 0 );
    auto &third = f.at_goal( 4, 0 );
    auto &child = f.at_goal( 5, 0 );
    exec::State *old[] = { &held };
    exec::State *split[] = { &first, &second, &third };
    exec::State *step[] = { &child };

    DispatchClock::time = {};
    search.start( root );
    ScoutedFixture::check_next( search, root );
    search.update( root, old );
    search.update( root, split );
    ScoutedFixture::check_next( search, first );
    search.update( first, step );
    ScoutedFixture::check_next( search, second );  // FIFO scout before handoff.
    ScoutedFixture::check_next( search, child );   // LIFO primary after handoff.
    ScoutedFixture::check_next( search, third );
    ScoutedFixture::check_next( search, held );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( handoff_to_empty_primary )
{
    ScoutedFixture f;
    search::Scouted< search::BFS, search::DFS, 0 > search( f.states, {}, {},
        []( const auto &, view< exec::State * > children )
            { return children.size() == 2; } );
    auto &root = f.at_goal( 0, 0 );
    auto &first = f.at_goal( 1, 0 );
    auto &second = f.at_goal( 2, 0 );
    exec::State *split[] = { &first, &second };
    search.start( root );
    ScoutedFixture::check_next( search, root );
    search.update( root, split );
    SYMSALA_CHECK( !search.empty() );

    // No scout dispatch: FIFO receives both states in their DFS publication order.
    ScoutedFixture::check_next( search, second );
    ScoutedFixture::check_next( search, first );
    SYMSALA_CHECK( search.empty() );
}

} // namespace sala::sym::test
