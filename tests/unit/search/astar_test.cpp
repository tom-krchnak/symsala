#include "framework.hpp"
#include "fixture/search.hpp"
#include "search/target_distances.hpp"
#include "search/astar.hpp"

namespace sala::sym::test
{

using search::TargetDistances;

constexpr static auto inf = TargetDistances::infinity;

SYMSALA_TEST( astar_search_cfg_target_distance_and_initializer_transition )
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

    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, 0, 0 } ),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, longer, 0 } ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, shorter, 0 } ),
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { 0, 0, 0 } ),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { target, 0, 0 } ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { 999, 0, 0 } ),
        .expected = inf,
    } );

    search::AStar search( program, "reach_error" );
    const auto initial = f.pending( 0, { { 0, 0, 0 } } );

    SYMSALA_CHECK_EQUAL( {
        .actual = search.distance( initial ),
        .expected = 2u,
    } );
}

SYMSALA_TEST( astar_search_flat_offsets_keep_function_block_and_instruction_boundaries )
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
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { main, 0, 0 } ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { main, next, 0 } ),
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.return_distance( { target, 0, 0 } ),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.return_distance( { empty, 0, 0 } ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { helper, empty_block, 0 } ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { helper, tail, 0 } ),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { helper, tail, 1 } ),
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { helper, 0, 1 } ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { main, next, 1 } ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = distances.distance( { helper, tail + 1, 0 } ),
        .expected = inf,
    } );
}

SYMSALA_TEST( astar_search_suspended_callers_resume_after_call_without_double_counting )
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

    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { callee, 0, 0 } ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, 0, 0 } ),
        .expected = 4u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { callee, 0, 0 } ),
        .expected = inf,
    } );

    search::AStar search( program, "reach_error" );
    const auto active = f.pending( 0, { { main, 0, 0 }, { callee, 0, 0 } } );
    const auto returning = f.pending( 1, { { main, 0, 0 }, { callee, 0, 1 } } );

    SYMSALA_CHECK_EQUAL( {
        .actual = search.distance( active ),
        .expected = 3u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.distance( returning ),
        .expected = 2u,
    } );
}

SYMSALA_TEST( astar_search_recursive_return_summaries_and_actual_stack_depth )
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

    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { recur, 0, 0 } ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { recur, again, 0 } ),
        .expected = 4u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, 0, 0 } ),
        .expected = 3u,
    } );

    search::AStar search( program, "reach_error" );
    const auto state = f.pending( 0, { { main, 0, 0 },
        { recur, again, 0 }, { recur, base, 0 } } );

    SYMSALA_CHECK_EQUAL( {
        .actual = search.distance( state ),
        .expected = 2u,
    } );
}

SYMSALA_TEST( astar_search_mutually_recursive_summaries_converge_from_a_base_return )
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
    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { b, 0, 0 } ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { a, 0, 0 } ),
        .expected = 4u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, 0, 0 } ),
        .expected = 5u,
    } );
}

SYMSALA_TEST( astar_search_targets_inside_callees_are_found_without_assuming_they_return )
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
    SYMSALA_CHECK_EQUAL( {
        .actual = info.distance( { main, 0, 0 } ),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = info.return_distance( { callee, 0, 0 } ),
        .expected = inf,
    } );
}

SYMSALA_TEST( astar_search_queue_uses_g_plus_h_then_distance_and_stable_fifo_order )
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

    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &far,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &near,
    } );

    near.depth = same.depth = 4;
    search.start( far );
    exec::State *ties[] = { &near, &same };
    search.update( far, ties );

    SYMSALA_CHECK_EQUAL( {
        .actual = search.size(),
        .expected = 3u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &near,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &same,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &far,
    } );
    SYMSALA_CHECK( search.empty() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        search.take() );

    search.start( near );
    search.update( near, first );
    search.start( same );
    SYMSALA_CHECK_EQUAL( {
        .actual = search.size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &same,
    } );
}

SYMSALA_TEST( astar_search_infinite_distance_states_are_retained_and_costs_saturate )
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

    SYMSALA_CHECK_EQUAL( {
        .actual = search.distance( unknown ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &known,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &search.take(),
        .expected = &unknown,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = TargetDistances::add( inf, 1 ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = TargetDistances::add( inf - 1, 2 ),
        .expected = inf,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = TargetDistances::add( 3, 4 ),
        .expected = 7u,
    } );
}

SYMSALA_TEST( astar_search_executor_prefers_a_short_target_path_over_dfs_branch_order )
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
    f.cover_error_call();

    const auto run_result = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result,
        .expected = exec::RunResult::Covered,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.executor->analysis().coverage_hit()->location.block,
        .expected = longer,
    } );

    const auto dfs_steps = f.executor->statistics().eval.instructions;
    f.config.search.strategy = search::Strategy::AStar;

    const auto run_result_2 = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result_2,
        .expected = exec::RunResult::Covered,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.executor->analysis().coverage_hit()->location.block,
        .expected = shorter,
    } );

    if constexpr ( Statistics::enabled )
        SYMSALA_CHECK( f.executor->statistics().eval.instructions < dfs_steps );

    const auto hit = f.executor->analysis().coverage_hit()->state;

    SYMSALA_CHECK_EQUAL( {
        .actual = f.executor->state( hit ).depth,
        .expected = 5u,
    } );
}

SYMSALA_TEST( astar_search_missing_target_does_not_prune_completed_or_unsupported_paths )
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

    f.cover_error_call( "missing_target" );
    f.config.search.strategy = search::Strategy::AStar;

    const auto run_result = f.run();

    SYMSALA_CHECK_EQUAL( {
        .actual = run_result,
        .expected = exec::RunResult::Incomplete,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.executor->num_states(),
        .expected = 2u,
    } );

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

    SYMSALA_CHECK_EQUAL( {
        .actual = completed,
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = unsupported,
        .expected = 1u,
    } );
}

SYMSALA_TEST( astar_search_astar_requires_a_target_but_dfs_does_not )
{
    SearchFixture f;

    const auto main = f.function();
    f.emit( main, 0, Opcode::RET );

    f.config.search.strategy = search::Strategy::AStar;
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
        f.run() );

    f.cover_error_call( "" );
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
        f.run() );

    f.config.search.strategy = static_cast< search::Strategy >( 99 );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        f.run() );
}

} // namespace sala::sym::test
