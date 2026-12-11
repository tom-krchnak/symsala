#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/state_lifetime.hpp"
#include "search/bfs.hpp"
#include "search/dfs.hpp"
#include "search/progress_astar.hpp"
#include "search/scouted.hpp"

#include <algorithm>
#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( terminal_states_do_not_remain_live_after_quiescent_reclamation )
{
    using Status = exec::State::Status;
    const std::array statuses = { Status::Completed, Status::Aborted,
        Status::Covered, Status::Infeasible, Status::Error, Status::Incomplete };

    for_subtests( combinations( statuses ), [ & ]( Status status )
    {
        ExecStatistics statistics;
        exec::StateManager states( statistics );
        auto &state = states.create( {} );

        states.set_status( state, status );
        SYMSALA_CHECK_EQUAL( {
            .actual = states.states().size(),
            .expected = 1
        } );

        states.reclaim_terminal_states();
        SYMSALA_CHECK( states.states().empty() );
    } );
}

SYMSALA_TEST( repeated_completed_paths_keep_only_a_bounded_live_frontier )
{
    ExecStatistics statistics;
    exec::StateManager states( statistics );
    auto &root = states.create( {} );
    std::size_t buckets = 0;
    for ( u32 i = 0; i < 100'000; ++i )
    {
        auto &child = states.fork( root );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.id,
            .expected = i + 1
        } );

        states.set_status( child, exec::State::Status::Completed );
        states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = states.states().size(),
            .expected = 1
        } );

        if ( i == 0 )
            buckets = states.states().bucket_count();

        SYMSALA_CHECK_EQUAL( {
            .actual = states.states().bucket_count(),
            .expected = buckets
        } );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = states.summary().states,
        .expected = 100'001
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = states.summary().count( exec::State::Status::Completed ),
        .expected = 100'000
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = states.summary().count( exec::State::Status::Running ),
        .expected = 1
    } );
    SYMSALA_CHECK( states.summary().terminals.empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = states.states().size(),
        .expected = 1
    } );
}

SYMSALA_TEST( state_borrows_are_stable_across_live_store_growth_and_retirement )
{
    StateLifetimeFixture f;
    auto &root = f.states.create( {} );
    const auto root_id = root.id;
    for ( u32 i = 0; i < 256; ++i )
        ( void ) f.states.fork( root );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( root_id ),
        .expected = &root
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = root.id,
        .expected = 0
    } );

    for ( u32 i = 1; i < 256; ++i )
        f.states.set_status( *f.states.find( i ), exec::State::Status::Infeasible );

    f.states.reclaim_terminal_states();
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 2
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( 1 ),
        .expected = nullptr
    } );

    auto &next = f.states.fork( root );
    SYMSALA_CHECK_EQUAL( {
        .actual = next.id,
        .expected = 257
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( root_id ),
        .expected = &root
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( 1 ),
        .expected = nullptr
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( 999 ),
        .expected = nullptr
    } );
}

SYMSALA_TEST( diagnostic_records_own_reasons_types_and_locations_in_state_id_order )
{
    exec::RunSummary summary;
    const std::string reason( 256, 'x' );
    {
        StateLifetimeFixture f;
        auto &program = f.states.create( {} );
        auto &fault = f.states.create( {} );
        auto &incomplete = f.states.create( {} );
        incomplete.depth = 19;

        f.terminal( incomplete, mem::SolverTimeout( reason + " incomplete" ) );
        f.terminal( fault, mem::InvalidAccess( reason + " fault" ) );
        f.terminal( program, exec::ProgramError{ reason + " program" } );

        f.states.reclaim_terminal_states();
        SYMSALA_CHECK( f.states.states().empty() );

        summary = f.states.summary();
    }

    // No State, SMT context, or program owner is alive here.
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.states,
        .expected = 3
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.count( exec::State::Status::Error ),
        .expected = 2
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.count( exec::State::Status::Incomplete ),
        .expected = 1
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.count( exec::State::Status::Running ),
        .expected = 0
    } );

    u32 expected = 0;
    for ( const auto &[ id, terminal ] : summary.terminals )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = id,
            .expected = expected++
        } );

        const auto location = terminal.location.value();
        SYMSALA_CHECK_EQUAL( {
            .actual = location.func,
            .expected = 1
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = location.block,
            .expected = 2
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = location.instr,
            .expected = 3
        } );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = expected,
        .expected = 3
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.terminals.at( 0 ).error.program_error().reason,
        .expected = reason + " program"
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.terminals.at( 1 ).error.fault().kind,
        .expected = mem::FaultKind::InvalidAccess
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.terminals.at( 1 ).error.reason(),
        .expected = reason + " fault"
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.terminals.at( 2 ).error.incomplete().kind,
        .expected = mem::IncompleteKind::SolverTimeout
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.terminals.at( 2 ).error.reason(),
        .expected = reason + " incomplete"
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = summary.terminals.at( 2 ).depth,
        .expected = 19
    } );
}

SYMSALA_TEST( result_priority_survives_reclamation_independently_of_optional_statistics )
{
    using Status = exec::State::Status;
    const std::array statuses = { Status::Completed, Status::Aborted,
        Status::Covered, Status::Infeasible, Status::Error, Status::Incomplete };

    for_subtests( combinations( statuses ),
        [ & ]( Status status )
    {
        StateLifetimeFixture f;
        auto &state = f.states.create( {} );
        f.states.set_status( state, status );
        f.states.reclaim_terminal_states();
        const auto expected = status == Status::Covered ? exec::RunResult::Covered
            : status == Status::Incomplete ? exec::RunResult::Incomplete
            : exec::RunResult::Exhausted;

        SYMSALA_CHECK_EQUAL( {
            .actual = exec::result( f.states ),
            .expected = expected
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().count( status ),
            .expected = 1
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.statistics.exec.states,
            .expected = statistics_count( 1 )
        } );

        auto &running = f.states.create( {} );
        SYMSALA_CHECK_EQUAL( {
            .actual = exec::result( f.states ),
            .expected = status == Status::Covered
                ? exec::RunResult::Covered : exec::RunResult::Incomplete
        } );

        f.states.set_status( running, Status::Covered );
        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = exec::result( f.states ),
            .expected = exec::RunResult::Covered
        } );

        f.states.reset();
        SYMSALA_CHECK( f.states.states().empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().states,
            .expected = 0
        } );
        SYMSALA_CHECK( f.states.summary().terminals.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().count( status ),
            .expected = 0
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = exec::result( f.states ),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.create( {} ).id,
            .expected = 0
        } );
    } );
}

SYMSALA_TEST( error_transition_publishes_a_complete_terminal_state_before_notification )
{
    const std::array errors = {
        exec::Terminal::Error{ exec::ProgramError{ "program error" } },
        exec::Terminal::Error{ mem::InvalidAccess( "memory fault" ) },
        exec::Terminal::Error{ mem::SolverTimeout( "solver timeout" ) }
    };

    for_subtests( combinations( errors ),
        [ & ]( const exec::Terminal::Error &error )
    {
        const auto status = error.is_incomplete()
            ? exec::State::Status::Incomplete
            : exec::State::Status::Error;
        bool released_with_terminal = false;
        StateLifetimeFixture f( [ & ]( const exec::State &state )
        {
            released_with_terminal = state.status() == status && state.terminal
                && state.terminal->error.reason() == error.reason();
        } );

        auto &state = f.states.create( {} );
        const auto id = state.id;
        const auto guard = f.smt.terms().fresh(
            "terminal_guard", f.smt.terms().bool_sort() );
        TerminalTransitionObserver observer( f.states );
        f.states.observe( &observer );

        f.states.finish_error( state, exec::Terminal{ guard,
            ProgramLocation{ 7, 8, 9 }, error } );

        SYMSALA_CHECK_EQUAL( {
            .actual = state.status(),
            .expected = status
        } );
        SYMSALA_CHECK( state.terminal.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.path_cond.size(),
            .expected = 1
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = observer.transitions,
            .expected = 1
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = observer.previous_status,
            .expected = exec::State::Status::Running
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = observer.status,
            .expected = status
        } );
        SYMSALA_CHECK( observer.has_terminal );
        SYMSALA_CHECK( observer.has_guard );
        SYMSALA_CHECK( observer.has_record );
        SYMSALA_CHECK( observer.has_count );

        f.states.reclaim_terminal_states();
        SYMSALA_CHECK( released_with_terminal );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.find( id ),
            .expected = nullptr
        } );

        const auto &record = f.states.summary().terminals.at( id );
        SYMSALA_CHECK_EQUAL( {
            .actual = record.status,
            .expected = status
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = record.error.reason(),
            .expected = error.reason()
        } );
        SYMSALA_CHECK( record.location.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = record.location->instr,
            .expected = 9
        } );

        f.states.observe( nullptr );
    } );
}

SYMSALA_TEST( error_transition_rejects_invalid_guards_foreign_states_and_repeated_finishes )
{
    StateLifetimeFixture f;
    StateLifetimeFixture foreign;
    auto &state = f.states.create( {} );
    auto &other = foreign.states.create( {} );
    auto &ctx = f.smt.terms();

    SYMSALA_CHECK_THROWS_AS( exc::Error, f.states.finish_error( state,
        exec::Terminal{ Expr{}, {}, exec::ProgramError{ "invalid" } } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.states.finish_error( state,
        exec::Terminal{ ctx.bv_one( 8 ), {}, exec::ProgramError{ "not boolean" } } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.states.finish_error( other,
        exec::Terminal{ ctx.TRUE, {}, exec::ProgramError{ "foreign" } } ) );

    SYMSALA_CHECK( !state.terminal );
    SYMSALA_CHECK( !other.terminal );
    SYMSALA_CHECK( state.path_cond.empty() );
    SYMSALA_CHECK( f.states.summary().terminals.empty() );

    SYMSALA_CHECK_EQUAL( {
        .actual = state.status(),
        .expected = exec::State::Status::Running
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = other.status(),
        .expected = exec::State::Status::Running
    } );

    f.states.finish_error( state,
        exec::Terminal{ ctx.TRUE, {}, exec::ProgramError{ "original" } } );
    SYMSALA_CHECK_THROWS_AS( exc::Error, f.states.finish_error( state,
        exec::Terminal{ ctx.TRUE, {}, exec::ProgramError{ "replacement" } } ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = state.terminal->error.reason(),
        .expected = "original"
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.summary().terminals.at( state.id ).error.reason(),
        .expected = "original"
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.summary().count( exec::State::Status::Error ),
        .expected = 1
    } );
}

SYMSALA_TEST( inspection_is_synchronous_opt_in_and_can_keep_an_owning_snapshot )
{
    InspectingStateLifetimeFixture f;
    auto &state = f.states.create( {} );
    state.global_bindings = make_ref< exec::GlobalBindings >();
    state.frames.push_back( exec::Frame{ .loc = { 4, 5, 6 } } );
    std::weak_ptr< const exec::GlobalBindings > lifetime = state.global_bindings;

    f.terminal( state, exec::ProgramError{ "snapshot" } );
    SYMSALA_CHECK( !f.snapshot );

    f.states.reclaim_terminal_states();
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( 0 ),
        .expected = nullptr
    } );
    SYMSALA_CHECK( f.snapshot.has_value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.snapshot->frame().loc.instr,
        .expected = 6
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.snapshot.value().terminal.value().error.reason(),
        .expected = "snapshot"
    } );
    SYMSALA_CHECK( !lifetime.expired() );

    f.snapshot.reset();
    SYMSALA_CHECK( lifetime.expired() );
}

SYMSALA_TEST( throwing_inspection_can_retry_after_partial_reclamation_without_stale_borrows )
{
    bool fail = true;
    std::vector< u32 > observed;
    StateLifetimeFixture f( [ & ]( const exec::State &state )
    {
        if ( state.id == 1 && fail )
            throw std::runtime_error( "inspection" );

        observed.push_back( state.id );
    } );

    for ( u32 i = 0; i < 3; ++i )
        f.terminal( f.states.create( {} ), exec::ProgramError{ "retired" } );

    SYMSALA_CHECK_THROWS_AS( std::runtime_error, f.states.reclaim_terminal_states() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.find( 0 ),
        .expected = nullptr
    } );
    SYMSALA_CHECK( f.states.find( 1 ) != nullptr );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.summary().terminals.size(),
        .expected = 3
    } );

    fail = false;
    f.states.reclaim_terminal_states();
    SYMSALA_CHECK_EQUAL( {
        .actual = observed,
        .expected = std::vector< u32 >( { 0, 1, 2 } )
    } );
    SYMSALA_CHECK( f.states.states().empty() );

    f.states.reclaim_terminal_states();
    SYMSALA_CHECK_EQUAL( {
        .actual = observed.size(),
        .expected = 3
    } );
}

SYMSALA_TEST( terminal_transition_allocation_failure_preserves_counters_status_and_retirement )
{
    const std::array allowances = { 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 16u };
    u32 failures = 0, successes = 0;

    for_subtests( combinations( allowances ),
        [ & ]( u32 allowance )
    {
        StateLifetimeFixture f;
        auto &state = f.states.create( {} );
        auto &ctx = f.smt.terms();
        const auto prefix = ctx.fresh( "prefix", ctx.bool_sort() );
        const auto guard = ctx.fresh( "terminal_guard", ctx.bool_sort() );
        state.path_cond.add( prefix );
        const exec::Terminal terminal{ guard, {},
            exec::ProgramError{ std::string( 256, 'a' ) } };

        TerminalTransitionObserver observer( f.states );
        f.states.observe( &observer );
        bool succeeded = false;
        {
            PathAllocationProbe probe( allowance );
            try
            {
                f.states.finish_error( state, terminal );
                succeeded = true;
            }
            catch ( const std::bad_alloc & )
            {}
        }

        if ( !succeeded )
        {
            ++failures;
            SYMSALA_CHECK( !state.terminal );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.path_cond.size(),
                .expected = 1
            } );
            SYMSALA_CHECK( state.path_cond.constraints().front().identical( prefix ) );
            SYMSALA_CHECK( !state.path_cond.known_truth( guard ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = observer.transitions,
                .expected = 0
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Running
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.summary().count( exec::State::Status::Running ),
                .expected = 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.summary().count( exec::State::Status::Error ),
                .expected = 0
            } );
            SYMSALA_CHECK( f.states.summary().terminals.empty() );

            f.states.reclaim_terminal_states();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.find( 0 ),
                .expected = &state
            } );

            f.states.finish_error( state, terminal );
        }
        else
            ++successes;

        SYMSALA_CHECK( state.terminal.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.path_cond.size(),
            .expected = 2
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = observer.transitions,
            .expected = 1
        } );
        SYMSALA_CHECK( observer.has_guard );
        SYMSALA_CHECK( observer.has_record );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().count( exec::State::Status::Running ),
            .expected = 0
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().count( exec::State::Status::Error ),
            .expected = 1
        } );

        f.states.reclaim_terminal_states();
        SYMSALA_CHECK( f.states.states().empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().terminals.at( 0 ).error.reason(),
            .expected = std::string( 256, 'a' )
        } );
        f.states.observe( nullptr );
    } );

    SYMSALA_CHECK( failures > 0 );
    SYMSALA_CHECK( successes > 0 );
}

SYMSALA_TEST( all_search_queues_can_outlive_reclaimed_state_objects_without_dereferencing_them )
{
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS,
        search::Strategy::AStar, search::Strategy::ProgressAStar, search::Strategy::AStar2 };

    for_subtests( combinations( strategies ),
        [ & ]( search::Strategy strategy )
    {
        LiveQueueFixture f;
        auto &retired = f.create();
        auto &live = f.create();
        const auto retired_id = retired.id;
        auto searcher = make_searcher( { strategy }, Program( f.program ), "reach_error", f.states );
        searcher->start( retired );
        {
            exec::State *successors[] = { &retired, &live };
            searcher->update( retired, successors );
        }

        f.states.set_status( retired, exec::State::Status::Completed );
        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.find( retired_id ),
            .expected = nullptr
        } );

        u32 expired = 0, selected_live = 0;
        while ( const auto id = searcher->take() )
        {
            const auto *state = f.states.find( *id );
            if ( *id == retired_id )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = state,
                    .expected = nullptr
                } );
                ++expired;
            }
            else
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = state,
                    .expected = &live
                } );
                ++selected_live;
            }
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = expired,
            .expected = 2
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = selected_live,
            .expected = 1
        } );
        SYMSALA_CHECK( searcher->empty() );
    } );
}

SYMSALA_TEST( progress_astar_rescores_using_copied_depth_after_queued_state_destruction )
{
    LiveQueueFixture f;
    auto &retired = f.create( 100 );
    auto &live = f.create( 1 );
    const auto retired_id = retired.id;
    search::ProgressAStar< DispatchClock > searcher( Program( f.program ), "reach_error" );
    DispatchClock::time = {};
    searcher.start( retired );
    {
        exec::State *successors[] = { &live };
        searcher.update( retired, successors );
    }

    f.states.set_status( retired, exec::State::Status::Infeasible );
    f.states.reclaim_terminal_states();
    DispatchClock::time += std::chrono::seconds( 90 );

    SYMSALA_CHECK_EQUAL( {
        .actual = searcher.take(),
        .expected = live.id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = searcher.take(),
        .expected = retired_id
    } );
    SYMSALA_CHECK( !searcher.take() );
}

SYMSALA_TEST( scout_handoff_resolves_ids_and_drops_retired_work_including_an_empty_handoff )
{
    for_subtests( combinations( std::array{ 0u, 1u, 2u } ), [ & ]( u32 retired_count )
    {
        LiveQueueFixture f;
        auto &root = f.create();
        auto &first = f.create();
        auto &second = f.create();
        const auto first_id = first.id, second_id = second.id;
        search::Scouted< search::AStar, search::DFS, 0 > searcher( f.states,
            search::AStar( Program( f.program ), "reach_error" ), {},
            []( const auto &, view< exec::State * > children ) { return children.size() == 2; } );

        searcher.start( root );
        SYMSALA_CHECK_EQUAL( {
            .actual = searcher.take(),
            .expected = root.id
        } );

        {
            exec::State *successors[] = { &first, &second };
            searcher.update( root, successors );
        }

        if ( retired_count >= 1 )
            f.states.set_status( first, exec::State::Status::Infeasible );
        if ( retired_count == 2 )
            f.states.set_status( second, exec::State::Status::Infeasible );

        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = searcher.take(),
            .expected = retired_count == 2 ? opt< u32 >{} : opt< u32 >{ second_id }
        } );

        if ( !retired_count )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = searcher.take(),
                .expected = first_id
            } );
        }
        SYMSALA_CHECK( !searcher.take() );
        SYMSALA_CHECK( searcher.empty() );
    } );
}

SYMSALA_TEST( executor_completed_paths_reclaim_objects_with_a_two_state_dfs_frontier )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        constexpr u32 branches = 64;
        CompletedPathsFixture f( branches, bits );
        exec::Executor *running = nullptr;
        u64 released = 0, maximum_live = 0;
        exec::Executor executor( Program( f.program ), f.config,
            [ & ]( const exec::State &state )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed
            } );
            ++released;
            maximum_live = std::max( maximum_live, running->num_live_states() );
        } );

        running = &executor;
        for ( u32 run = 0; run < 2; ++run )
        {
            released = maximum_live = 0;
            SYMSALA_CHECK_EQUAL( {
                .actual = executor.run(),
                .expected = exec::RunResult::Exhausted
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = executor.num_states(),
                .expected = branches + 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = executor.num_live_states(),
                .expected = 0
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = released,
                .expected = branches + 1
            } );
            SYMSALA_CHECK( maximum_live <= 2 );
            SYMSALA_CHECK_EQUAL( {
                .actual = executor.summary().count( exec::State::Status::Completed ),
                .expected = branches + 1
            } );
            SYMSALA_CHECK( executor.summary().terminals.empty() );
            SYMSALA_CHECK_EQUAL( {
                .actual = executor.find_live_state( 0 ),
                .expected = nullptr
            } );
        }
    } );
}

SYMSALA_TEST( live_store_allocation_failures_do_not_consume_ids_or_change_summary )
{
    constexpr std::array forks = { false, true };
    constexpr std::array allowances = { 0u, 1u, 2u, 3u, 4u };

    for_subtests( combinations( forks, allowances ),
        [ & ]( bool fork, u32 allowance )
    {
        StateLifetimeFixture f;
        auto &root = f.states.create( {} );
        root.frames.push_back( exec::Frame{ .loc = { 7, 8, 9 } } );
        bool succeeded = false;
        {
            PathAllocationProbe probe( allowance );
            try
            {
                if ( fork )
                    (void) f.states.fork( root );
                else
                    (void) f.states.create( {} );
                succeeded = true;
            }
            catch ( const std::bad_alloc & )
            {}
        }

        if ( !succeeded )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.summary().states,
                .expected = 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.summary().count( exec::State::Status::Running ),
                .expected = 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.states().size(),
                .expected = 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.find( 0 ),
                .expected = &root
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.create( {} ).id,
                .expected = 1
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().states,
            .expected = 2
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = root.frame().loc.func,
            .expected = 7
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = root.frame().loc.instr,
            .expected = 9
        } );
    } );
}

SYMSALA_TEST( invalid_and_revival_transitions_do_not_corrupt_functional_counts )
{
    StateLifetimeFixture f;
    auto &state = f.states.create( {} );

    const auto invalid = static_cast< exec::State::Status >( 7 );
    SYMSALA_CHECK_THROWS_AS( exc::Assert, f.states.set_status( state, invalid ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = state.status(),
        .expected = exec::State::Status::Running
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.summary().count( exec::State::Status::Running ),
        .expected = 1
    } );

    f.states.set_status( state, exec::State::Status::Completed );
    f.states.set_status( state, exec::State::Status::Completed );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        f.states.set_status( state, exec::State::Status::Running ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.summary().count( exec::State::Status::Running ),
        .expected = 0
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.summary().count( exec::State::Status::Completed ),
        .expected = 1
    } );

    f.states.reclaim_terminal_states();
    SYMSALA_CHECK( f.states.states().empty() );
}

} // namespace sala::sym::test
