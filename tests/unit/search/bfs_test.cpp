#include "framework.hpp"
#include "fixture/search.hpp"
#include "search/bfs.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( bfs_fifo_across_updates )
{
    search::BFS search;
    exec::State left( 0, {} ), middle( 1, {} ), right( 2, {} ), child( 3, {} );
    search.start( left );
    SYMSALA_CHECK( &search.take() == &left );

    // One dispatch may publish successors in more than one callback.
    exec::State *first[] = { &left, &middle };
    exec::State *last[] = { &right };
    search.update( left, first );
    search.update( left, last );
    SYMSALA_CHECK( search.size() == 3 );
    SYMSALA_CHECK( &search.take() == &left );

    // A continuation can reuse the parent's address. It must not jump the queue.
    exec::State *next[] = { &left, &child };
    search.update( left, next );
    SYMSALA_CHECK( &search.take() == &middle );
    search.update( middle, {} );
    for ( auto *expected : { &right, &left, &child } )
        SYMSALA_CHECK( &search.take() == expected );
    SYMSALA_CHECK( search.empty() );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, search.take() );
}

SYMSALA_TEST( bfs_start_replaces_pending_states )
{
    search::BFS search;
    exec::State old( 0, {} ), initial( 1, {} );
    search.start( old );
    search.start( initial );
    SYMSALA_CHECK( search.size() == 1 );
    SYMSALA_CHECK( &search.take() == &initial );
    SYMSALA_CHECK( search.empty() );
}

SYMSALA_TEST( bfs_runs_without_a_property )
{
    SearchFixture f;
    const auto main = f.function();
    f.emit( main, 0, Opcode::RET );
    f.config.search.strategy = search::Strategy::BFS;
    SYMSALA_CHECK( f.run() == exec::RunResult::Exhausted );
    SYMSALA_CHECK( f.state().status() == exec::State::Status::Completed );
}

} // namespace sala::sym::test
