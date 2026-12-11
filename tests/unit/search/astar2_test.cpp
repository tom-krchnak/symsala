#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/astar2.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( astar2_paper_score )
{
    AStar2Fixture f;
    auto search = f.scheduler();
    auto path = f.pending( 0, { f.root } );
    auto rival = f.pending( 1, { f.right } );
    path.depth = 5000; // Accumulated instruction depth must not enter the score.

    const auto first = [ & ]( unsigned visits, ProgramLocation competitor )
    {
        path.frame().loc = f.root;
        search.start( path );
        SYMSALA_CHECK_EQUAL( {
            .actual = search.take(),
            .expected = path.id
        } );
        f.step( search, path, f.left ); // first rank g=2
        f.step( search, path, f.continuation ); // new observation does NOT raise left's rank
        for ( unsigned i = 2; i < visits; ++i )
            f.step( search, path, f.left );

        path.frame().loc = f.left;
        rival.frame().loc = competitor;
        exec::State *children[] = { &path, &rival };
        search.update( path, children );
        return search.take();
    };

    SYMSALA_CHECK_EQUAL( {
        .actual = first( 3, f.right ),
        .expected = path.id
    } );  // 1 + 0, FIFO tie with h=1
    SYMSALA_CHECK_EQUAL( {
        .actual = first( 4, f.right ),
        .expected = rival.id
    } ); // 1 + 2 log10(2) > 1
    SYMSALA_CHECK_EQUAL( {
        .actual = first( 5, f.far ),
        .expected = path.id
    } );    // 1 + 2 log10(3) < 2
    SYMSALA_CHECK_EQUAL( {
        .actual = first( 6, f.far ),
        .expected = rival.id
    } );   // 1 + 2 log10(4) > 2
}

SYMSALA_TEST( astar2_forked_histories )
{
    AStar2Fixture f;
    auto search = f.scheduler();
    auto path = f.pending( 0, { f.root } );
    auto sibling = f.pending( 1, { f.right } );
    search.start( path );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
    f.step( search, path, f.left );
    f.step( search, path, f.left );

    // One dispatch may publish a reused parent, report a terminal outcome, then
    // separately publish a fork. The callback argument need not be the taken state.
    f.publish( search, path );                 // third visit to left, older ticket
    search.update( sibling, {} );
    f.publish( search, sibling );              // first visit to right
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
    f.publish( search, path );                 // fourth visit to left: penalized
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = sibling.id
    } );
    sibling.frame().loc = f.left;
    f.publish( search, sibling );              // only the third on this path
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = sibling.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( astar2_keeps_last_observation )
{
    AStar2Fixture f;
    auto search = f.scheduler();
    auto path = f.pending( 0, { f.root } );
    auto fresh = f.pending( 1, { f.right } );
    search.start( path );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
    for ( unsigned i = 0; i < 6; ++i )
        f.step( search, path, f.left );

    // No new observation at this NOP's fall-through. Keep the last penalty
    // (1 < 2 log10(4) < 2) but compute h at the new PC (h=0).
    auto far = f.pending( 2, { f.far } );
    path.frame().loc = f.interior;
    f.publish( search, path );
    f.publish( search, fresh );
    f.publish( search, far );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = fresh.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = far.id
    } );
}

SYMSALA_TEST( astar2_tie_is_fifo_not_remaining_distance )
{
    AStar2Fixture f;
    auto search = f.scheduler();
    auto path = f.pending( 0, { f.root } );
    auto far = f.pending( 1, { f.far } );
    search.start( path );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
    for ( unsigned i = 0; i < 12; ++i )
        f.step( search, path, f.left );

    path.frame().loc = f.interior; // h=0, g=2, mu=12: total 2
    f.publish( search, far );      // h=2, first visit: same total, older ticket
    f.publish( search, path );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = far.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = path.id
    } );
}

SYMSALA_TEST( astar2_call_continuations_and_external_substeps )
{
    AStar2Fixture f;
    auto search = f.scheduler();
    auto path = f.pending( 0, { f.root } );
    auto fresh = f.pending( 1, { f.right } );
    for ( unsigned visits : { 3u, 4u } )
    {
        path.frame().loc = f.root;
        search.start( path );
        SYMSALA_CHECK_EQUAL( {
            .actual = search.take(),
            .expected = path.id
        } );
        for ( unsigned i = 1; i < visits; ++i )
            f.step( search, path, f.continuation );

        path.external.emplace( exec::StringScan{ .kind = exec::StringKind::Strlen } );
        for ( unsigned i = 0; i < 6; ++i )
            f.step( search, path, f.continuation );
        path.external.reset();
        f.publish( search, path );
        f.publish( search, fresh );
        SYMSALA_CHECK_EQUAL( {
            .actual = search.take(),
            .expected = visits == 3 ? path.id : fresh.id
        } );
    }
}

SYMSALA_TEST( astar2_retains_unknowns_and_resets )
{
    AStar2Fixture f;
    auto search = f.scheduler();
    auto empty = f.pending( 0, {} );
    auto unknown = f.pending( 1, { { 0, 999, 0 } } );
    auto live = f.pending( 2, { f.root } );
    search.start( empty );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = empty.id
    } );
    exec::State *children[] = { &unknown, &empty, &live };
    search.update( empty, children );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.size(),
        .expected = 3
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = live.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = unknown.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = empty.id
    } );
    SYMSALA_CHECK( !search.take() );

    search.update( empty, children );
    search.start( live );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.size(),
        .expected = 1
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.take(),
        .expected = live.id
    } );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( astar2_retained_sibling_chain )
{
    const std::array chain_lengths = { 1u, 65u, 257u };

    for_subtests( combinations( chain_lengths ), [ & ]( const u32 forks )
    {
        AStar2ChainFixture f( forks );
        auto search = f.scheduler();
        auto path = f.pending( 0, { f.root } );
        auto rival = f.pending( forks + 1, { f.far } );
        std::vector< exec::State > siblings;
        siblings.reserve( forks );
        for ( u32 i = 0; i < forks; ++i )
            siblings.push_back( f.pending( i + 1, {} ) );

        search.start( path );
        SYMSALA_CHECK_EQUAL( {
            .actual = search.take(),
            .expected = path.id
        } );

        for ( u32 i = 0; i < forks; ++i )
        {
            path.frame().loc = f.points[ i ];
            exec::State *children[] = { &siblings[ i ], &path };
            search.update( path, children );
            SYMSALA_CHECK_EQUAL( {
                .actual = search.take(),
                .expected = path.id
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = search.size(),
            .expected = forks
        } );

        for ( u32 i = 0; i < forks; ++i )
        {
            auto &sibling = siblings[ i ];
            SYMSALA_CHECK_EQUAL( {
                .actual = search.take(),
                .expected = sibling.id
            } );
            sibling.frames.push_back( exec::Frame{
                .loc = f.points.back(), .scope = sibling.new_scope() } );
            for ( u32 visit = 0; visit < 3; ++visit )
                f.step( search, sibling, f.points.back() );

            // This fresh observation has rank i+2 on this prefix, not the
            // completed continuation's rank. The fourth visit costs g*log10(2).
            f.publish( search, sibling );
            f.publish( search, rival );

            SYMSALA_CHECK_EQUAL( {
                .actual = search.take(),
                .expected = i < 2 ? sibling.id : rival.id
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = search.take(),
                .expected = i < 2 ? rival.id : sibling.id
            } );
        }

        SYMSALA_CHECK( search.empty() );
    } );
}

} // namespace sala::sym::test
