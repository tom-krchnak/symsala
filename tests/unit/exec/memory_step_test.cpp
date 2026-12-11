#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory_step.hpp"
#include "fixture/query_failure.hpp"
#include "exec/exec.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( conditional_store )
{
    const std::array initialized_cases = { false, true };

    for_subtests( combinations( pointer_widths, initialized_cases ),
        [ & ]( u32 bits, const auto initialized )
    {
        MemoryStepFixture f( bits );

        const auto address = f.allocate( initialized
            ? mem::InitialContents::Zero
            : mem::InitialContents::Uninitialized );
        auto spec = f.store_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        f.store( address, f.value( 7, 32 ), spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( f.failures.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes[ 0 ],
            .expected = f.state,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 2u,
        } );

        for ( const auto *state : f.successes )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = state->frame().loc.instr,
                .expected = 1u,
            } );
            SYMSALA_CHECK( f.feasible( *state ) );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.successes[ 0 ], address, 4 )
                .numeral_u64(),
            .expected = 7u,
        } );

        if ( initialized )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.memory->load( *f.successes[ 1 ], address, 4 )
                    .numeral_u64(),
                .expected = 0u,
            } );
        }
        else
        {
            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.memory->load( *f.successes[ 1 ], address, 4 ) );
        }
    } );
}

SYMSALA_TEST( conditional_load )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        const auto address = f.allocate();
        f.memory->store( *f.state, address, 4, f.value( 17, 32 ) );
        auto spec = f.load_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        spec.fallback = f.value( 42, 32 );
        f.load( address, spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.failures.empty() );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.values[ 0 ],
            .expected = ite( spec.enable, f.value( 17, 32 ), *spec.fallback ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( load_fault_fallback )
{
    const std::array kind_cases =
        {
            mem::FaultKind::InvalidAccess,
            mem::FaultKind::OutOfBounds,
            mem::FaultKind::Uninitialized,
            mem::FaultKind::UseAfterLifetime,
            mem::FaultKind::PermissionDenied,
        };

    for_subtests( combinations( pointer_widths, kind_cases ),
        [ & ]( u32 bits, const auto kind )
    {
        MemoryStepFixture f( bits );

        auto address = f.allocate( kind == mem::FaultKind::Uninitialized
            ? mem::InitialContents::Uninitialized
            : mem::InitialContents::Zero );

        if ( kind == mem::FaultKind::InvalidAccess )
            address = f.value( 0, bits );
        else if ( kind == mem::FaultKind::OutOfBounds )
            address = address + f.value( 1, bits );
        else if ( kind == mem::FaultKind::UseAfterLifetime )
            f.memory->deallocate( *f.state, address );
        else if ( kind == mem::FaultKind::PermissionDenied )
        {
            address = f.memory->allocate( *f.state, mem::AllocRequest{
                .size = f.value( 4, bits ), .contents = mem::InitialContents::Zero,
                .permissions = { .read = false } } );
        }

        auto spec = f.load_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        spec.fallback = f.value( 42, 32 );
        f.load( address, spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes[ 0 ],
            .expected = f.state,
        } );

        const auto &failed = *f.failures[ 0 ];

        SYMSALA_CHECK_EQUAL( {
            .actual = failed.terminal->error.fault().kind,
            .expected = kind,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = failed.terminal->guard,
            .expected = spec.enable,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = failed.frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK( f.feasible( failed ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.values[ 0 ].numeral_u64(),
            .expected = 42u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 1u,
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.peek( *f.failures[ 0 ], failed.frame().locals()[ 1 ], 4 ) );
    } );
}

SYMSALA_TEST( symbolic_null_fallback )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        const auto address = f.ctx.fresh( "address", f.ctx.bv_sort( bits ) );
        f.state->path_cond.add( address == f.value( 0, bits ) );
        auto spec = f.load_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        spec.fallback = f.value( 42, 32 );
        f.load( address, spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures.size(),
            .expected = 1u,
        } );

        const auto &error = f.failures[ 0 ]->terminal->error.fault();

        SYMSALA_CHECK_EQUAL( {
            .actual = error.kind,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.values[ 0 ].numeral_u64(),
            .expected = 42u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures[ 0 ]->frame().loc.instr,
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolic_load_outcomes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        const auto live = f.allocate();
        const auto dead = f.allocate();
        f.memory->deallocate( *f.state, dead );
        const auto choice = f.ctx.fresh( "alias", f.ctx.bv_sort( 8 ) );
        const auto pointer = ite( choice == f.value( 0, 8 ), live,
            ite( choice == f.value( 1, 8 ), f.value( 0, bits ), dead ) );
        f.load( pointer, f.load_spec() );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.values[ 0 ].numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes[ 0 ]->frame().loc.instr,
            .expected = 1u,
        } );

        unsigned nulls = 0;
        unsigned retired = 0;
        for ( const auto *state : f.failures )
        {
            SYMSALA_CHECK( f.feasible( *state ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = state->frame().loc.instr,
                .expected = 0u,
            } );

            const auto kind = state->terminal->error.fault().kind;
            if ( kind == mem::FaultKind::InvalidAccess )
                ++nulls;
            else
            {
                ++retired;
                SYMSALA_CHECK_EQUAL( {
                    .actual = kind,
                    .expected = mem::FaultKind::UseAfterLifetime,
                } );
            }

            SYMSALA_CHECK( f.storage( state->mem ).is_pages() );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = nulls,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = retired,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( symbolic_store_snapshots )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        const auto live = f.allocate();
        const auto dead = f.allocate();
        f.memory->deallocate( *f.state, dead );
        const auto choose = f.ctx.fresh( "valid_store_alias", f.ctx.bool_sort() );
        const auto pointer = ite( choose, live, dead );
        auto spec = f.store_spec();
        spec.enable = f.ctx.fresh( "store_enabled", f.ctx.bool_sort() );
        f.store( pointer, f.value( 7, 32 ), spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures.size(),
            .expected = 1u,
        } );

        for ( auto *state : f.successes )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = state->frame().loc.instr,
                .expected = 1u,
            } );

            const auto value = f.peek( *state, live, 4 );
            const auto expected = ite( spec.enable,
                f.value( 7, 32 ), f.value( 0, 32 ) );
            const auto proven = f.queries.must_be_true( value == expected,
                state->path_cond.constraints() );

            SYMSALA_CHECK( proven.has_value() && proven.value() );
        }

        const auto &failed = *f.failures[ 0 ];

        SYMSALA_CHECK_EQUAL( {
            .actual = failed.terminal->error.fault().kind,
            .expected = mem::FaultKind::UseAfterLifetime,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = failed.frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.peek( failed, live, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK( f.storage( failed ).is_pages() );
    } );
}

SYMSALA_TEST( store_bounds_failure )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        const auto address = f.allocate();
        f.memory->store( *f.state, address, 4, f.value( 17, 32 ) );
        const auto interior = address + f.value( 1, bits );
        auto spec = f.store_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        f.store( interior, f.value( 99, 32 ), spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures[ 0 ]->terminal->error.fault().kind,
            .expected = mem::FaultKind::OutOfBounds,
        } );

        for ( auto *state : { f.successes[ 0 ], f.failures[ 0 ] } )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.peek( *state, address, 4 ).numeral_u64(),
                .expected = 17u,
            } );
        }
    } );
}

SYMSALA_TEST( store_path_pruning )
{
    const std::array enabled_cases = { false, true };

    for_subtests( combinations( pointer_widths, enabled_cases ),
        [ & ]( u32 bits, const auto enabled )
    {
        MemoryStepFixture f( bits );

        const auto address = f.allocate();
        f.memory->store( *f.state, address, 4, f.value( 17, 32 ) );
        auto spec = f.store_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        f.state->path_cond.add( enabled
            ? spec.enable
            : !spec.enable );
        f.store( address, f.value( 7, 32 ), spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.failures.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, address, 4 ).numeral_u64(),
            .expected = enabled ? 7u : 17u,
        } );
    } );
}

SYMSALA_TEST( fault_path_pruning )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        auto spec = f.load_spec();
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        spec.fallback = f.value( 42, 32 );
        f.state->path_cond.add( !spec.enable );
        f.load( f.value( 0, bits ), spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( f.failures.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.values[ 0 ].numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( disabled_access )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        auto load = f.load_spec();
        load.enable = f.ctx.bool_val( false );
        load.fallback = f.value( 7, 32 );
        f.load( f.value( 0, bits ), load );
        auto store = f.store_spec();
        store.enable = f.ctx.bool_val( false );
        f.store( f.value( 0, bits ), f.value( 99, 32 ), store );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.successes.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( f.failures.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->frame().loc.instr,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( *f.state, f.local( 1 ), 4 ).numeral_u64(),
            .expected = 7u,
        } );
    } );
}

SYMSALA_TEST( multiple_successes )
{
    MemoryStepFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    auto step = mem::Memory::Step< Expr >::success( a, f.memory->fork( f.state->mem ),
        f.value( 11, 32 ) );
    step.add_success( !a && b, f.memory->fork( f.state->mem ), f.value( 22, 32 ) );
    step.add_success( !a && !b, f.memory->fork( f.state->mem ), f.value( 33, 32 ) );
    f.consume( std::move( step ), [ & ]( exec::State &state, Expr value )
        { f.loaded( state, std::move( value ) ); } );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.successes.size(),
        .expected = 3u,
    } );
    SYMSALA_CHECK( f.failures.empty() );

    for ( u32 i = 0; i < 3; ++i )
    {
        auto &state = *f.successes[ i ];

        SYMSALA_CHECK( f.feasible( state ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.frame().loc.instr,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.memory->load( state, state.frame().locals()[ 1 ], 4 )
                .numeral_u64(),
            .expected = 11u * ( i + 1 ),
        } );
    }
}

SYMSALA_TEST( outcome_installation )
{
    MemoryStepFixture f;

    const auto address = f.allocate();
    exec::State enabled( 99, f.memory->fork( f.state->mem ) );
    exec::State disabled( 100, f.memory->fork( f.state->mem ) );

    f.memory->store( enabled, address, 4, f.value( 11, 32 ) );
    f.memory->store( disabled, address, 4, f.value( 22, 32 ) );
    const auto guard = f.ctx.fresh( "guard", f.ctx.bool_sort() );
    auto step = mem::Memory::Step< Unit >::success(
        guard, std::move( enabled.mem ), Unit{} );
    step.add_success( !guard, std::move( disabled.mem ), Unit{} );

    f.consume( std::move( step ), [ & ]( exec::State &state, Unit value )
    {
        if ( f.successes.empty() )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = f.states.states().size(),
                .expected = 2u,
            } );

            for ( u32 i = 0; i < 2; ++i )
            {
                auto &successor = *f.states.find( static_cast< u32 >( i ) );

                SYMSALA_CHECK_EQUAL( {
                    .actual = successor.frame().loc.instr,
                    .expected = 0u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.memory->load( successor, address, 4 ).numeral_u64(),
                    .expected = 11u * ( i + 1 ),
                } );
            }
        }

        f.stored( state, value );
    } );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.successes.size(),
        .expected = 2u,
    } );
}

SYMSALA_TEST( uncovered_outcomes )
{
    for ( const auto partial : { false, true } )
    {
        subtest( "uncovered_outcomes_" + std::to_string( partial ), [ = ]
        {
            MemoryStepFixture f;

            const auto guard = partial
                ? f.ctx.fresh( "guard", f.ctx.bool_sort() )
                : f.ctx.bool_val( false );
            auto step = mem::Memory::Step< Expr >::success( guard,
                f.memory->fork( f.state->mem ), f.value( 99, 32 ) );

            f.consume( std::move( step ), [ & ]( exec::State &state, Expr value )
                    { f.loaded( state, std::move( value ) ); } );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.successes.size(),
                .expected = partial
                    ? 1u
                    : 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.failures.size(),
                .expected = 1u,
            } );

            const auto &error = f.failures[ 0 ]->terminal->error.incomplete();

            SYMSALA_CHECK_EQUAL( {
                .actual = error.kind,
                .expected = mem::IncompleteKind::SolverFailure,
            } );
            SYMSALA_CHECK( f.feasible( *f.failures[ 0 ] ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.failures[ 0 ]->frame().loc.instr,
                .expected = 0u,
            } );
        } );
    }
}

SYMSALA_TEST( infeasible_path )
{
    MemoryStepFixture f;

    const auto address = f.allocate();
    f.state->path_cond.add( f.ctx.bool_val( false ) );
    f.load( address, f.load_spec() );

    SYMSALA_CHECK( f.successes.empty() && f.failures.empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.state->status(),
        .expected = exec::State::Status::Infeasible,
    } );
}

SYMSALA_TEST( ordinary_memory_reuses_path_feasibility )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryStepFixture f( bits );

        const auto a = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
        f.state->path_cond.add( a );
        const auto before = f._stats.solver.queries;
        const auto source = f.allocate();
        const auto destination = f.allocate();
        for ( u32 i = 0; i < 10; ++i )
        {
            f.memory->store( *f.state, source, 4, f.value( i, 32 ) );
            const auto loaded = f.memory->load( *f.state, source, 4 );
            SYMSALA_CHECK_EQUAL( {
                .actual = loaded.numeral_u64(),
                .expected = i,
            } );
            f.memory->copy( *f.state, destination, source, f.value( 4, bits ),
                mem::OverlapPolicy::Disallow );
            f.memory->fill( *f.state, destination, f.value( 0, 8 ), f.value( 4, bits ) );
        }
        f.memory->deallocate( *f.state, source );
        f.memory->deallocate( *f.state, destination );
        SYMSALA_CHECK( f.state->path_cond.known_feasible() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.solver.queries - before,
            .expected = statistics_count( 1 ),
        } );

        f.state->path_cond.add( !a );
        SYMSALA_CHECK( !f.state->path_cond.known_feasible() );
        const auto arms = f.memory->MemoryAccess::load( *f.state, source, 4 );
        SYMSALA_CHECK( arms.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->status(),
            .expected = exec::State::Status::Infeasible,
        } );
    } );
}

SYMSALA_TEST( invalid_guards_and_services )
{
    MemoryStepFixture f;

    smt::Context other( smt::ProviderKind::Z3 );
    SolverStatistics _stats;
    exec::Queries foreign_queries( other.solvers(), _stats );

    for ( const auto &guard : { Expr{}, f.value( 1, 1 ), other.terms().bool_val( true ) } )
    {
        auto step = mem::Memory::Step< Unit >::success( f.ctx.TRUE,
            f.memory->fork( f.state->mem ), Unit{} );
        step.add_success( guard, f.memory->fork( f.state->mem ), Unit{} );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.consume( std::move( step ), [ & ]( exec::State &state, Unit value )
                    { f.stored( state, value ); } ) );
    }

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        exec::MemoryAccess( f.config, f.ctx, f.states, foreign_queries ) );
    SYMSALA_CHECK( f.successes.empty() && f.failures.empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.states.states().size(),
        .expected = 1u,
    } );
}

SYMSALA_TEST( terminal_states )
{
    MemoryStepFixture f;

    f.states.set_status( *f.state, exec::State::Status::Completed );
    auto step = mem::Memory::Step< Unit >::success( f.ctx.bool_val( true ),
        f.memory->fork( f.state->mem ), Unit{} );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.consume( std::move( step ), [ & ]( exec::State &state, Unit value )
            { f.stored( state, value ); } ) );
    SYMSALA_CHECK( f.successes.empty() && f.failures.empty() );
}

SYMSALA_TEST( unconditional_coverage_preserves_all_arms )
{
    QueryFailureFixture f;

    exec::StateManager states( f._stats.exec );
    auto &state = states.create( mem::State{} );
    auto step = mem::Memory::Step< Unit >::success( f.ctx.TRUE, mem::State{}, Unit{} );
    step.add_success( f.ctx.FALSE, mem::State{}, Unit{} );
    step.add( mem::Memory::Step< Unit >::failure( f.ctx.TRUE,
        mem::OutOfBounds( "overlapping fault" ) ) );
    step.add( mem::Memory::Step< Unit >::incomplete( f.ctx.TRUE,
        "overlapping incomplete" ) );

    const auto before = f.faults.simplifications;
    f.faults.stage = QueryStage::Make;
    exec::MemoryTransitions transitions( states, f.queries );
    const auto arms = transitions.apply( state, std::move( step ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.simplifications,
        .expected = before
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 3u
    } );
    SYMSALA_CHECK( arms[ 0 ].result.has_value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 1 ].result.error().fault().kind,
        .expected = mem::FaultKind::OutOfBounds
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 2 ].result.error().incomplete().kind,
        .expected = mem::IncompleteKind::Unsupported
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.faults.stage,
        .expected = QueryStage::Make
    } );
}

SYMSALA_TEST( unconditional_coverage_preserves_unknown_arm )
{
    for ( const auto true_first : { false, true } )
    {
        QueryFailureFixture f;

        exec::StateManager states( f._stats.exec );
        auto &state = states.create( mem::State{} );
        const auto guard = f.ctx.fresh( "unproved_guard", f.ctx.bool_sort() );
        auto step = mem::Memory::Step< Unit >::success(
            true_first ? f.ctx.TRUE : guard, mem::State{}, Unit{} );
        step.add_success( true_first ? guard : f.ctx.TRUE, mem::State{}, Unit{} );
        f.faults.unknown = true;
        exec::MemoryTransitions transitions( states, f.queries );
        const auto arms = transitions.apply( state, std::move( step ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = arms.size(),
            .expected = 2u
        } );
        const auto success = true_first ? 0u : 1u;
        const auto failure = 1u - success;
        SYMSALA_CHECK( arms[ success ].result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ success ].state,
            .expected = &state
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = arms[ failure ].result.error().incomplete().kind,
            .expected = mem::IncompleteKind::SolverUnknown
        } );
        SYMSALA_CHECK( arms[ failure ].state != &state );
        SYMSALA_CHECK( arms[ failure ].state->path_cond.constraints().empty() );
    }
}

SYMSALA_TEST( certified_singleton_preserves_path )
{
    QueryFailureFixture f;

    exec::StateManager states( f._stats.exec );
    auto &state = states.create( mem::State{} );
    const auto prefix = f.ctx.fresh( "prefix", f.ctx.bool_sort() );
    state.path_cond.add( prefix );
    const auto proof = f.queries.may_be_true_on_path( f.ctx.TRUE, state.path_cond );
    SYMSALA_CHECK( proof.has_value() && proof.value() );
    auto step = mem::Memory::Step< Expr >::success(
        f.ctx.TRUE, mem::State{}, f.ctx.bv_val( 11, 32 ) );
    f.faults.unknown = true;

    exec::MemoryTransitions transitions( states, f.queries );
    const auto arms = transitions.apply( state, std::move( step ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 1u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 0 ].state,
        .expected = &state
    } );
    SYMSALA_CHECK( arms[ 0 ].guard.is_true() );
    SYMSALA_CHECK( arms[ 0 ].result.has_value() );
    SYMSALA_CHECK( state.path_cond.known_feasible() );
    SYMSALA_CHECK_EQUAL( {
        .actual = state.path_cond.constraints().size(),
        .expected = 1u
    } );
}

SYMSALA_TEST( certified_singleton_rejects_foreign_path )
{
    QueryFailureFixture f;
    QueryFailureFixture foreign;
    exec::StateManager states( f._stats.exec );
    auto &state = states.create( mem::State{} );
    state.path_cond.add( foreign.ctx.fresh( "prefix", foreign.ctx.bool_sort() ) );
    const auto proof = foreign.queries.may_be_true_on_path( foreign.ctx.TRUE, state.path_cond );
    SYMSALA_CHECK( proof.has_value() && proof.value() );

    exec::MemoryTransitions transitions( states, f.queries );
    auto step = mem::Memory::Step< Unit >::success( f.ctx.TRUE, mem::State{}, Unit{} );
    SYMSALA_CHECK_THROWS_AS( exc::Error, transitions.apply( state, std::move( step ) ) );
}

SYMSALA_TEST( unproved_success )
{
    QueryFailureFixture f;

    exec::StateManager states( f._stats.exec );
    auto &state = states.create( mem::State{} );
    state.path_cond.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
    auto step = mem::Memory::Step< Expr >::success(
        f.ctx.bool_val( true ), mem::State{}, f.ctx.bv_val( 11, 32 ) );

    f.faults.unknown = true;
    exec::MemoryTransitions transitions( states, f.queries );
    const auto arms = transitions.apply( state, std::move( step ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 1u,
    } );

    const auto &error = arms[ 0 ].result.error().incomplete();

    SYMSALA_CHECK_EQUAL( {
        .actual = error.kind,
        .expected = mem::IncompleteKind::SolverUnknown,
    } );
}

SYMSALA_TEST( query_failure_isolation )
{
    QueryFailureFixture f;

    exec::StateManager states( f._stats.exec );
    auto &state = states.create( mem::State{} );
    const auto guard = f.ctx.fresh( "guard", f.ctx.bool_sort() );
    auto step = mem::Memory::Step< Expr >::failure( guard,
        mem::OutOfBounds( "unproved fault" ) );
    step.add_success( !guard, mem::State{}, f.ctx.bv_val( 22, 32 ) );
    f.faults.unknown_at = 1;
    f.faults.reason = "timeout";
    exec::MemoryTransitions transitions( states, f.queries );
    const auto arms = transitions.apply( state, std::move( step ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 2u,
    } );

    const auto &error = arms[ 0 ].result.error().incomplete();

    SYMSALA_CHECK_EQUAL( {
        .actual = error.kind,
        .expected = mem::IncompleteKind::SolverTimeout,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = error.reason,
        .expected = "timeout",
    } );
    SYMSALA_CHECK( arms[ 0 ].state != &state );
    SYMSALA_CHECK( arms[ 0 ].state->path_cond.constraints().empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 1 ].state,
        .expected = &state,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = arms[ 1 ].result.value().numeral_u64(),
        .expected = 22u,
    } );
}

SYMSALA_TEST( memory_adapter_constructs_from_context_and_layout_without_a_program )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        QueryFailureFixture f;
        ExecConfig config{ .layout = { .ptr_bits = bits } };
        exec::StateManager states( f._stats.exec );
        exec::MemoryAccess memory( config, f.ctx, states, f.queries );

        SYMSALA_CHECK_EQUAL( {
            .actual = &memory.ctx(),
            .expected = &f.ctx
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = memory.layout().ptr_bits,
            .expected = bits
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = memory.null_ptr().width(),
            .expected = bits
        } );

        auto &state = states.create( memory.initial() );
        const auto allocated = memory.allocate( state,
            mem::AllocRequest{ .size = f.ctx.bv_one( bits ) } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocated.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( allocated[ 0 ].result.has_value() );

        const auto address = allocated[ 0 ].result.value().base;
        SYMSALA_CHECK_EQUAL( {
            .actual = address.width(),
            .expected = bits
        } );

        const auto stored = memory.store( state, address, 1, f.ctx.bv_val( 171, 8 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = stored.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( stored[ 0 ].result.has_value() );

        const auto loaded = memory.load( state, address, 1 );
        SYMSALA_CHECK_EQUAL( {
            .actual = loaded.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK( loaded[ 0 ].result.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = loaded[ 0 ].result.value().numeral_u64(),
            .expected = 171u
        } );
    } );
}

SYMSALA_TEST( fixture_failures_keep_diagnostics_after_reclamation )
{
    const std::array incomplete_cases = { false, true };

    for_subtests( combinations( pointer_widths, incomplete_cases ),
        [ & ]( u32 bits, bool incomplete )
    {
        MemoryStepFixture f( bits );
        const auto id = f.state->id;
        const auto error = incomplete
            ? exec::Terminal::Error{ mem::SolverTimeout( "fixture failure" ) }
            : exec::Terminal::Error{ mem::InvalidAccess( "fixture failure" ) };
        const auto status = incomplete
            ? exec::State::Status::Incomplete
            : exec::State::Status::Error;

        f.failed( *f.state, error, f.ctx.TRUE );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.failures.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().terminals.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.summary().terminals.at( id ).status,
            .expected = status
        } );

        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.find( id ),
            .expected = nullptr
        } );

        const auto &record = f.states.summary().terminals.at( id );
        SYMSALA_CHECK_EQUAL( {
            .actual = record.error.reason(),
            .expected = "fixture failure"
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = record.error.is_incomplete(),
            .expected = incomplete
        } );
    } );
}

} // namespace sala::sym::test
