#include "framework.hpp"
#include "fixture/search.hpp"
#include "search/target_distances.hpp"
#include "search/astar.hpp"


namespace sala::sym::test
{

using search::TargetDistances;

constexpr static auto inf = TargetDistances::infinity;

SYMSALA_TEST( astar_search )
{
    subtest( "cfg_target_distance_and_initializer_transition", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto target = f.function( "reach_error" );
        const auto longer = f.block( main );
        const auto shorter = f.block( main );

        f.emit( main, 0, Opcode::BRANCH, "c", { f.constant( 0, 1 ) } );
        f.successors( main, 0, { longer, shorter } );
        f.emit( main, longer, Opcode::NOP );
        f.emit( main, longer, Opcode::NOP );
        f.emit( main, longer, Opcode::CALL, "f", { target } );
        f.emit( main, shorter, Opcode::CALL, "f", { target } );
        f.emit( target, 0, Opcode::HALT );

        const Program program( f.program );
        const TargetDistances info( program, "reach_error" );

        SYMSALA_CHECK_EQUAL( info.distance( { main, 0, 0 } ), 1u );
        SYMSALA_CHECK_EQUAL( info.distance( { main, longer, 0 } ), 2u );
        SYMSALA_CHECK_EQUAL( info.distance( { main, shorter, 0 } ), 0u );
        SYMSALA_CHECK_EQUAL( info.return_distance( { 0, 0, 0 } ), 1u );
        SYMSALA_CHECK_EQUAL( info.return_distance( { target, 0, 0 } ), inf );
        SYMSALA_CHECK_EQUAL( info.distance( { 999, 0, 0 } ), inf );

        search::AStar search( program, "reach_error" );
        const auto initial = f.pending( 0, { { 0, 0, 0 } } );
        SYMSALA_CHECK_EQUAL( search.distance( initial ), 2u );
    } );

    subtest( "flat_offsets_keep_function_block_and_instruction_boundaries", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto next = f.block( main );
        const auto empty = static_cast< u32 >( f.program.functions().size() );

        f.program.push_back_function( "empty" );
        const auto target = f.function( "reach_error" );
        const auto helper = f.function( "helper" );
        const auto empty_block = f.block( helper );
        const auto tail = f.block( helper );

        f.emit( main, 0, Opcode::NOP );
        f.emit( main, 0, Opcode::JUMP );
        f.successors( main, 0, { next } );
        f.emit( main, next, Opcode::CALL, "f", { target } );
        f.emit( target, 0, Opcode::RET );
        f.emit( helper, 0, Opcode::RET );
        f.emit( helper, tail, Opcode::NOP );
        f.emit( helper, tail, Opcode::CALL, "f", { target } );

        const TargetDistances distances( Program( f.program ), "reach_error" );
        SYMSALA_CHECK_EQUAL( distances.distance( { main, 0, 0 } ), 2u );
        SYMSALA_CHECK_EQUAL( distances.distance( { main, next, 0 } ), 0u );
        SYMSALA_CHECK_EQUAL( distances.return_distance( { target, 0, 0 } ), 1u );
        SYMSALA_CHECK_EQUAL( distances.return_distance( { empty, 0, 0 } ), inf );
        SYMSALA_CHECK_EQUAL( distances.distance( { helper, empty_block, 0 } ), inf );
        SYMSALA_CHECK_EQUAL( distances.distance( { helper, tail, 0 } ), 1u );
        SYMSALA_CHECK_EQUAL( distances.distance( { helper, tail, 1 } ), 0u );
        SYMSALA_CHECK_EQUAL( distances.distance( { helper, 0, 1 } ), inf );
        SYMSALA_CHECK_EQUAL( distances.distance( { main, next, 1 } ), inf );
        SYMSALA_CHECK_EQUAL( distances.distance( { helper, tail + 1, 0 } ), inf );
    } );

    subtest( "suspended_callers_resume_after_call_without_double_counting", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto callee = f.function( "callee" );
        const auto target = f.function( "reach_error" );

        f.emit( main, 0, Opcode::CALL, "f", { callee } );
        f.emit( main, 0, Opcode::NOP );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( callee, 0, Opcode::NOP );
        f.emit( callee, 0, Opcode::RET );

        const Program program( f.program );
        const TargetDistances info( program, "reach_error" );
        SYMSALA_CHECK_EQUAL( info.return_distance( { callee, 0, 0 } ), 2u );
        SYMSALA_CHECK_EQUAL( info.distance( { main, 0, 0 } ), 4u );
        SYMSALA_CHECK_EQUAL( info.distance( { callee, 0, 0 } ), inf );

        search::AStar search( program, "reach_error" );
        const auto active = f.pending( 0, { { main, 0, 0 }, { callee, 0, 0 } } );
        const auto returning = f.pending( 1, { { main, 0, 0 }, { callee, 0, 1 } } );
        SYMSALA_CHECK_EQUAL( search.distance( active ), 3u );
        SYMSALA_CHECK_EQUAL( search.distance( returning ), 2u );
    } );

    subtest( "recursive_return_summaries_and_actual_stack_depth", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto recur = f.function( "recur" );
        const auto target = f.function( "reach_error" );
        const auto base = f.block( recur );
        const auto again = f.block( recur );

        f.emit( main, 0, Opcode::CALL, "f", { recur } );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( recur, 0, Opcode::BRANCH, "c", { f.constant( 0, 1 ) } );
        f.successors( recur, 0, { base, again } );
        f.emit( recur, base, Opcode::RET );
        f.emit( recur, again, Opcode::CALL, "f", { recur } );
        f.emit( recur, again, Opcode::RET );


        const Program program( f.program );
        const TargetDistances info( program, "reach_error" );
        SYMSALA_CHECK_EQUAL( info.return_distance( { recur, 0, 0 } ), 2u );
        SYMSALA_CHECK_EQUAL( info.return_distance( { recur, again, 0 } ), 4u );
        SYMSALA_CHECK_EQUAL( info.distance( { main, 0, 0 } ), 3u );

        search::AStar search( program, "reach_error" );
        const auto state = f.pending( 0, { { main, 0, 0 },
            { recur, again, 0 }, { recur, base, 0 } } );
        SYMSALA_CHECK_EQUAL( search.distance( state ), 2u );
    } );

    subtest( "mutually_recursive_summaries_converge_from_a_base_return", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto a = f.function( "a" );
        const auto b = f.function( "b" );
        const auto target = f.function( "reach_error" );
        const auto base = f.block( b );
        const auto again = f.block( b );

        f.emit( main, 0, Opcode::CALL, "f", { a } );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( a, 0, Opcode::CALL, "f", { b } );
        f.emit( a, 0, Opcode::RET );
        f.emit( b, 0, Opcode::BRANCH, "c", { f.constant( 0, 1 ) } );
        f.successors( b, 0, { base, again } );
        f.emit( b, base, Opcode::RET );
        f.emit( b, again, Opcode::CALL, "f", { a } );
        f.emit( b, again, Opcode::RET );

        const TargetDistances info( Program( f.program ), "reach_error" );
        SYMSALA_CHECK_EQUAL( info.return_distance( { b, 0, 0 } ), 2u );
        SYMSALA_CHECK_EQUAL( info.return_distance( { a, 0, 0 } ), 4u );
        SYMSALA_CHECK_EQUAL( info.distance( { main, 0, 0 } ), 5u );
    } );

    subtest( "targets_inside_callees_are_found_without_assuming_they_return", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto callee = f.function( "callee" );
        const auto target = f.function( "reach_error" );

        f.program.function_ref( target ).set_external( true );
        f.emit( main, 0, Opcode::CALL, "f", { callee } );
        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( callee, 0, Opcode::NOP );
        f.emit( callee, 0, Opcode::CALL, "f", { target } );

        const TargetDistances info( Program( f.program ), "reach_error" );
        SYMSALA_CHECK_EQUAL( info.distance( { main, 0, 0 } ), 2u );
        SYMSALA_CHECK_EQUAL( info.return_distance( { callee, 0, 0 } ), inf );
    } );

    subtest( "queue_uses_g_plus_h_then_distance_and_stable_fifo_order", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto target = f.function( "reach_error" );

        for ( unsigned i = 0; i < 5; ++i )
            f.emit( main, 0, Opcode::NOP );

        f.emit( main, 0, Opcode::CALL, "f", { target } );

        const Program program( f.program );
        search::AStar search( program, "reach_error" );
        auto far = f.pending( 0, { { main, 0, 0 } } );
        auto near = f.pending( 1, { { main, 0, 4 } } );
        auto same = f.pending( 2, { { main, 0, 4 } } );

        near.depth = 10;
        search.start( near );
        exec::State *first[] = { &far };
        search.update( near, first );
        SYMSALA_CHECK( &search.take() == &far );
        SYMSALA_CHECK( &search.take() == &near );

        near.depth = same.depth = 4;
        search.start( far );
        exec::State *ties[] = { &near, &same };
        search.update( far, ties );
        SYMSALA_CHECK_EQUAL( search.size(), 3u );
        SYMSALA_CHECK( &search.take() == &near );
        SYMSALA_CHECK( &search.take() == &same );
        SYMSALA_CHECK( &search.take() == &far );
        SYMSALA_CHECK( search.empty() );
        SYMSALA_CHECK_THROWS_AS( search.take(), exc::Error );

        search.start( near );
        search.update( near, first );
        search.start( same );
        SYMSALA_CHECK_EQUAL( search.size(), 1u );
        SYMSALA_CHECK( &search.take() == &same );
    } );

    subtest( "infinite_distance_states_are_retained_and_costs_saturate", []
    {
        SearchFixture f;

        const auto main = f.function();
        const auto target = f.function( "reach_error" );
        const auto loop = f.block( main );

        f.emit( main, 0, Opcode::CALL, "f", { target } );
        f.emit( main, loop, Opcode::JUMP );
        f.successors( main, loop, { loop } );

        const Program program( f.program );
        search::AStar search( program, "reach_error" );
        auto unknown = f.pending( 0, { { main, loop, 0 } } );
        auto known = f.pending( 1, { { main, 0, 0 } } );
        known.depth = inf;
        search.start( unknown );
        exec::State *next[] = { &known };
        search.update( unknown, next );

        SYMSALA_CHECK_EQUAL( search.distance( unknown ), inf );
        SYMSALA_CHECK( &search.take() == &known );
        SYMSALA_CHECK( &search.take() == &unknown );
        SYMSALA_CHECK_EQUAL( TargetDistances::add( inf, 1 ), inf );
        SYMSALA_CHECK_EQUAL( TargetDistances::add( inf - 1, 2 ), inf );
        SYMSALA_CHECK_EQUAL( TargetDistances::add( 3, 4 ), 7u );
    } );

    subtest( "executor_prefers_a_short_target_path_over_dfs_branch_order", []
    {
        SearchFixture f;

        const auto main = f.function( "main", { 4, 8 } );
        const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { 8 } );

        f.program.function_ref( nondet ).set_external( true );
        const auto target = f.function( "reach_error" );
        const auto longer = f.block( main );
        const auto shorter = f.block( main );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
        f.emit( main, 0, Opcode::BRANCH, "l", { 0 } );
        f.successors( main, 0, { longer, shorter } );

        for ( unsigned i = 0; i < 20; ++i )
            f.emit( main, longer, Opcode::NOP );

        f.emit( main, longer, Opcode::CALL, "f", { target } );
        f.emit( main, shorter, Opcode::CALL, "f", { target } );
        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "reach_error" };
        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Covered );
        SYMSALA_CHECK_EQUAL( f.executor->analysis().coverage_hit()->location.block, longer );

        const auto dfs_steps = f.executor->statistics().eval.instructions;
        f.config.search.strategy = search::Strategy::AStar;
        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Covered );
        SYMSALA_CHECK_EQUAL( f.executor->analysis().coverage_hit()->location.block, shorter );

        if constexpr ( Statistics::enabled )
            SYMSALA_CHECK( f.executor->statistics().eval.instructions < dfs_steps );

        const auto hit = f.executor->analysis().coverage_hit()->state;
        SYMSALA_CHECK_EQUAL( f.executor->state( hit ).depth, 5u );
    } );

    subtest( "missing_target_does_not_prune_completed_or_unsupported_paths", []
    {
        SearchFixture f;

        const auto main = f.function( "main", { 4, 8 } );
        const auto nondet = f.function( "__VERIFIER_nondet_uint", {}, { 8 } );

        f.program.function_ref( nondet ).set_external( true );
        const auto unknown = f.function( "unsupported" );

        f.program.function_ref( unknown ).set_external( true );
        const auto done = f.block( main );
        const auto incomplete = f.block( main );

        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { nondet, 1 } );
        f.emit( main, 0, Opcode::BRANCH, "l", { 0 } );
        f.successors( main, 0, { done, incomplete } );
        f.emit( main, done, Opcode::RET );
        f.emit( main, incomplete, Opcode::CALL, "f", { unknown } );
        f.emit( main, incomplete, Opcode::RET );

        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "missing_target" };
        f.config.search.strategy = search::Strategy::AStar;
        SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
        SYMSALA_CHECK_EQUAL( f.executor->num_states(), 2u );

        unsigned completed = 0;
        unsigned unsupported = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            if ( f.state( i ).status() == exec::State::Status::Completed )
                ++completed;
            else
            {
                ++unsupported;
                SYMSALA_CHECK( f.state( i ).terminal->error.is_incomplete() );
            }
        }

        SYMSALA_CHECK_EQUAL( completed, 1u );
        SYMSALA_CHECK_EQUAL( unsupported, 1u );
    } );

    subtest( "astar_requires_a_target_but_dfs_does_not", []
    {
        SearchFixture f;
        const auto main = f.function();
        f.emit( main, 0, Opcode::RET );

        f.config.search.strategy = search::Strategy::AStar;
        SYMSALA_CHECK_THROWS_AS( f.run(), exc::Unsupported );

        f.config.analysis = Coverage{ Coverage::Kind::ErrorCall, "" };
        SYMSALA_CHECK_THROWS_AS( f.run(), exc::Unsupported );

        f.config.search.strategy = static_cast< search::Strategy >( 99 );
        SYMSALA_CHECK_THROWS_AS( f.run(), exc::Assert );
    } );
}

} // namespace sala::sym::test
