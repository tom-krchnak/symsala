#include "framework.hpp"
#include "fixture/memory_step.hpp"
#include "fixture/query_failure.hpp"
#include "exec/exec.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( guarded_memory_steps )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "conditional_store_completes_each_state_once", [ = ]
        {
            for ( const auto initialized : { false, true } )
            {
                MemoryStepFixture f( bits );
                const auto address = f.allocate( initialized ? mem::InitialContents::Zero
                    : mem::InitialContents::Uninitialized );
                auto spec = f.store_spec();
                spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
                f.store( address, f.value( 7, 32 ), spec );

                SYMSALA_CHECK_EQUAL( f.successes.size(), 2u );
                SYMSALA_CHECK( f.failures.empty() );
                SYMSALA_CHECK( f.successes[ 0 ] == f.state );
                SYMSALA_CHECK_EQUAL( f.states.states().size(), 2u );
                for ( const auto *state : f.successes )
                {
                    SYMSALA_CHECK_EQUAL( state->frame().loc.instr, 1u );
                    SYMSALA_CHECK( f.feasible( *state ) );
                }
                SYMSALA_CHECK_EQUAL( f.memory->load( *f.successes[ 0 ], address, 4 )
                    .numeral_u64(), 7u );
                if ( initialized )
                    SYMSALA_CHECK_EQUAL( f.memory->load( *f.successes[ 1 ], address, 4 )
                        .numeral_u64(), 0u );
                else
                    SYMSALA_CHECK_THROWS_AS( f.memory->load( *f.successes[ 1 ], address, 4 ),
                        exc::Error );
            }
        } );

        subtest( prefix + "conditional_initialized_load_returns_one_ite_value", [ = ]
        {
            MemoryStepFixture f( bits );
            const auto address = f.allocate();
            f.memory->store( *f.state, address, 4, f.value( 17, 32 ) );
            auto spec = f.load_spec();
            spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            spec.fallback = f.value( 42, 32 );
            f.load( address, spec );

            SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
            SYMSALA_CHECK( f.failures.empty() );
            SYMSALA_CHECK_EXPR( f.solvers, f.values[ 0 ],
                ite( spec.enable, f.value( 17, 32 ), *spec.fallback ) );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 1u );
        } );

        subtest( prefix + "load_faults_preserve_a_disabled_fallback", [ = ]
        {
            for ( const auto kind : { mem::FaultKind::InvalidAccess, mem::FaultKind::OutOfBounds,
                mem::FaultKind::Uninitialized, mem::FaultKind::UseAfterLifetime,
                mem::FaultKind::PermissionDenied } )
            {
                MemoryStepFixture f( bits );
                auto address = f.allocate( kind == mem::FaultKind::Uninitialized
                    ? mem::InitialContents::Uninitialized : mem::InitialContents::Zero );
                if ( kind == mem::FaultKind::InvalidAccess )
                    address = f.value( 0, bits );
                else if ( kind == mem::FaultKind::OutOfBounds )
                    address = address + f.value( 1, bits );
                else if ( kind == mem::FaultKind::UseAfterLifetime )
                    f.memory->deallocate( *f.state, address );
                else if ( kind == mem::FaultKind::PermissionDenied )
                    address = f.memory->allocate( *f.state, mem::AllocRequest{
                        .size = f.value( 4, bits ), .contents = mem::InitialContents::Zero,
                        .permissions = { .read = false } } );
                auto spec = f.load_spec();
                spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
                spec.fallback = f.value( 42, 32 );
                f.load( address, spec );

                SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
                SYMSALA_CHECK_EQUAL( f.failures.size(), 1u );
                SYMSALA_CHECK( f.successes[ 0 ] == f.state );
                const auto &failed = *f.failures[ 0 ];
                SYMSALA_CHECK_EQUAL( failed.terminal->error.fault().kind, kind );
                SYMSALA_CHECK_EXPR( f.solvers, failed.terminal->guard, spec.enable );
                SYMSALA_CHECK_EQUAL( failed.frame().loc.instr, 0u );
                SYMSALA_CHECK( f.feasible( failed ) );
                SYMSALA_CHECK_EQUAL( f.values[ 0 ].numeral_u64(), 42u );
                SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 1u );
                SYMSALA_CHECK_THROWS_AS( f.peek( *f.failures[ 0 ],
                    failed.frame().locals[ 1 ], 4 ), exc::Error );
            }
        } );

        subtest( prefix + "symbolic_null_address_keeps_the_disabled_load_path", [ = ]
        {
            MemoryStepFixture f( bits );
            const auto address = f.ctx.fresh( "address", f.ctx.bv_sort( bits ) );
            f.state->path_cond.add( address == f.value( 0, bits ) );
            auto spec = f.load_spec();
            spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            spec.fallback = f.value( 42, 32 );
            f.load( address, spec );

            SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.failures.size(), 1u );
            const auto &error = f.failures[ 0 ]->terminal->error.fault();
            SYMSALA_CHECK_EQUAL( error.kind, mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK_EQUAL( f.values[ 0 ].numeral_u64(), 42u );
            SYMSALA_CHECK_EQUAL( f.failures[ 0 ]->frame().loc.instr, 0u );
        } );

        subtest( prefix + "symbolic_load_keeps_valid_null_and_retired_alternatives", [ = ]
        {
            MemoryStepFixture f( bits );
            const auto live = f.allocate();
            const auto dead = f.allocate();
            f.memory->deallocate( *f.state, dead );
            const auto choice = f.ctx.fresh( "alias", f.ctx.bv_sort( 8 ) );
            const auto pointer = ite( choice == f.value( 0, 8 ), live,
                ite( choice == f.value( 1, 8 ), f.value( 0, bits ), dead ) );
            f.load( pointer, f.load_spec() );

            SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.failures.size(), 2u );
            SYMSALA_CHECK_EQUAL( f.values[ 0 ].numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.successes[ 0 ]->frame().loc.instr, 1u );

            unsigned nulls = 0;
            unsigned retired = 0;
            for ( const auto *state : f.failures )
            {
                SYMSALA_CHECK( f.feasible( *state ) );
                SYMSALA_CHECK_EQUAL( state->frame().loc.instr, 0u );
                const auto kind = state->terminal->error.fault().kind;
                if ( kind == mem::FaultKind::InvalidAccess )
                    ++nulls;
                else
                {
                    ++retired;
                    SYMSALA_CHECK_EQUAL( kind, mem::FaultKind::UseAfterLifetime );
                }

                SYMSALA_CHECK( mem::memory_data( state->mem ).storage.is_pages() );
            }

            SYMSALA_CHECK_EQUAL( nulls, 1u );
            SYMSALA_CHECK_EQUAL( retired, 1u );
        } );

        subtest( prefix + "conditional_symbolic_store_preserves_both_successes_and_fault_snapshot", [ = ]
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

            SYMSALA_CHECK_EQUAL( f.successes.size(), 2u );
            SYMSALA_CHECK_EQUAL( f.failures.size(), 1u );

            for ( auto *state : f.successes )
            {
                SYMSALA_CHECK_EQUAL( state->frame().loc.instr, 1u );

                const auto value = f.peek( *state, live, 4 );
                const auto expected = ite( spec.enable, f.value( 7, 32 ), f.value( 0, 32 ) );
                const auto proven = f.queries.must_be_true( value == expected, state->path_cond.constraints() );
                SYMSALA_CHECK( proven.has_value() && proven.value() );
            }

            const auto &failed = *f.failures[ 0 ];
            SYMSALA_CHECK_EQUAL( failed.terminal->error.fault().kind, mem::FaultKind::UseAfterLifetime );
            SYMSALA_CHECK_EQUAL( failed.frame().loc.instr, 0u );
            SYMSALA_CHECK_EQUAL( f.peek( failed, live, 4 ).numeral_u64(), 0u );
            SYMSALA_CHECK( mem::memory_data( failed.mem ).storage.is_pages() );
        } );

        subtest( prefix + "store_bounds_failure_does_not_mutate_either_path", [ = ]
        {
            MemoryStepFixture f( bits );
            const auto address = f.allocate();
            f.memory->store( *f.state, address, 4, f.value( 17, 32 ) );
            const auto interior = address + f.value( 1, bits );
            auto spec = f.store_spec();
            spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            f.store( interior, f.value( 99, 32 ), spec );

            SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.failures.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.failures[ 0 ]->terminal->error.fault().kind,
                mem::FaultKind::OutOfBounds );
            for ( auto *state : { f.successes[ 0 ], f.failures[ 0 ] } )
                SYMSALA_CHECK_EQUAL( f.peek( *state, address, 4 ).numeral_u64(), 17u );
        } );

        subtest( prefix + "path_constraints_discard_the_impossible_store_outcome", [ = ]
        {
            for ( const auto enabled : { false, true } )
            {
                MemoryStepFixture f( bits );
                const auto address = f.allocate();
                f.memory->store( *f.state, address, 4, f.value( 17, 32 ) );
                auto spec = f.store_spec();
                spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
                f.state->path_cond.add( enabled ? spec.enable
                    : !spec.enable );
                f.store( address, f.value( 7, 32 ), spec );

                SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
                SYMSALA_CHECK( f.failures.empty() );
                SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
                SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, address, 4 ).numeral_u64(),
                    enabled ? 7u : 17u );
            }
        } );

        subtest( prefix + "path_constraints_prune_an_infeasible_fault", [ = ]
        {
            MemoryStepFixture f( bits );
            auto spec = f.load_spec();
            spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            spec.fallback = f.value( 42, 32 );
            f.state->path_cond.add( !spec.enable );
            f.load( f.value( 0, bits ), spec );

            SYMSALA_CHECK_EQUAL( f.successes.size(), 1u );
            SYMSALA_CHECK( f.failures.empty() );
            SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
            SYMSALA_CHECK_EQUAL( f.values[ 0 ].numeral_u64(), 42u );
        } );

        subtest( prefix + "disabled_accesses_skip_null_and_complete_once", [ = ]
        {
            MemoryStepFixture f( bits );
            auto load = f.load_spec();
            load.enable = f.ctx.bool_val( false );
            load.fallback = f.value( 7, 32 );
            f.load( f.value( 0, bits ), load );
            auto store = f.store_spec();
            store.enable = f.ctx.bool_val( false );
            f.store( f.value( 0, bits ), f.value( 99, 32 ), store );

            SYMSALA_CHECK_EQUAL( f.successes.size(), 2u );
            SYMSALA_CHECK( f.failures.empty() );
            SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 2u );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, f.local( 1 ), 4 ).numeral_u64(), 7u );
        } );
    }

    subtest( "more_than_two_successes_get_independent_completions", []
    {
        MemoryStepFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        auto step = mem::Memory::Step< Expr >::success( a, f.memory->fork( f.state->mem ),
            f.value( 11, 32 ) );
        step.add_success( !a && b, f.memory->fork( f.state->mem ), f.value( 22, 32 ) );
        step.add_success( !a && !b, f.memory->fork( f.state->mem ), f.value( 33, 32 ) );
        f.consume( std::move( step ),
            [ & ]( exec::State &state, Expr value ) { f.loaded( state, std::move( value ) ); } );

        SYMSALA_CHECK_EQUAL( f.successes.size(), 3u );
        SYMSALA_CHECK( f.failures.empty() );
        for ( u32 i = 0; i < 3; ++i )
        {
            auto &state = *f.successes[ i ];
            SYMSALA_CHECK( f.feasible( state ) );
            SYMSALA_CHECK_EQUAL( state.frame().loc.instr, 1u );
            SYMSALA_CHECK_EQUAL( f.memory->load( state, state.frame().locals[ 1 ], 4 )
                .numeral_u64(), 11u * ( i + 1 ) );
        }
    } );

    subtest( "every_outcome_is_installed_before_the_first_arm_is_used", []
    {
        MemoryStepFixture f;
        const auto address = f.allocate();
        exec::State enabled( 99, f.memory->fork( f.state->mem ) );
        exec::State disabled( 100, f.memory->fork( f.state->mem ) );
        f.memory->store( enabled, address, 4, f.value( 11, 32 ) );
        f.memory->store( disabled, address, 4, f.value( 22, 32 ) );
        const auto guard = f.ctx.fresh( "guard", f.ctx.bool_sort() );
        auto step = mem::Memory::Step< Unit >::success( guard, std::move( enabled.mem ), Unit{} );
        step.add_success( !guard, std::move( disabled.mem ), Unit{} );
        f.consume( std::move( step ), [ & ]( exec::State &state, Unit value )
        {
            if ( f.successes.empty() )
            {
                SYMSALA_CHECK_EQUAL( f.states.states().size(), 2u );
                for ( u32 i = 0; i < 2; ++i )
                {
                    auto &successor = *f.states.states()[ i ];
                    SYMSALA_CHECK_EQUAL( successor.frame().loc.instr, 0u );
                    SYMSALA_CHECK_EQUAL( f.memory->load( successor, address, 4 ).numeral_u64(),
                        11u * ( i + 1 ) );
                }
            }
            f.stored( state, value );
        } );
        SYMSALA_CHECK_EQUAL( f.successes.size(), 2u );
    } );

    for ( const auto partial : { false, true } )
    {
        subtest( "uncovered_outcomes_" + std::to_string( partial ), [ = ]
        {
            MemoryStepFixture f;
            const auto guard = partial ? f.ctx.fresh( "guard", f.ctx.bool_sort() )
                : f.ctx.bool_val( false );
            auto step = mem::Memory::Step< Expr >::success( guard, f.memory->fork( f.state->mem ),
                f.value( 99, 32 ) );
            f.consume( std::move( step ),
                [ & ]( exec::State &state, Expr value )
                    { f.loaded( state, std::move( value ) ); } );

            SYMSALA_CHECK_EQUAL( f.successes.size(), partial ? 1u : 0u );
            SYMSALA_CHECK_EQUAL( f.failures.size(), 1u );
            const auto &error = f.failures[ 0 ]->terminal->error.incomplete();
            SYMSALA_CHECK_EQUAL( error.kind, mem::IncompleteKind::SolverFailure );
            SYMSALA_CHECK( f.feasible( *f.failures[ 0 ] ) );
            SYMSALA_CHECK_EQUAL( f.failures[ 0 ]->frame().loc.instr, 0u );
        } );
    }

    subtest( "an_infeasible_path_has_no_outcomes", []
    {
        MemoryStepFixture f;
        const auto address = f.allocate();
        f.state->path_cond.add( f.ctx.bool_val( false ) );
        f.load( address, f.load_spec() );

        SYMSALA_CHECK( f.successes.empty() && f.failures.empty() );
        SYMSALA_CHECK_EQUAL( f.state->status(), exec::State::Status::Infeasible );
    } );

    subtest( "invalid_guards_and_foreign_query_services_are_caller_errors", []
    {
        MemoryStepFixture f;
        smt::Context other( smt::ProviderKind::Z3 );
        SolverStatistics _stats;
        exec::Queries foreign_queries( other.solvers(), _stats );
        for ( const auto &guard : { Expr{}, f.value( 1, 1 ), other.terms().bool_val( true ) } )
        {
            auto step = mem::Memory::Step< Unit >::success( guard,
                f.memory->fork( f.state->mem ), Unit{} );
            SYMSALA_CHECK_THROWS_AS( f.consume( std::move( step ),
                [ & ]( exec::State &state, Unit value )
                    { f.stored( state, value ); } ), exc::Error );
        }
        SYMSALA_CHECK_THROWS_AS( exec::MemoryAccess( Program( f.program ),
            f.config, f.ctx, f.states, foreign_queries ), exc::Error );
        SYMSALA_CHECK( f.successes.empty() && f.failures.empty() );
        SYMSALA_CHECK_EQUAL( f.states.states().size(), 1u );
    } );

    subtest( "terminal_states_cannot_consume_another_step", []
    {
        MemoryStepFixture f;
        f.states.set_status( *f.state, exec::State::Status::Completed );
        auto step = mem::Memory::Step< Unit >::success( f.ctx.bool_val( true ),
            f.memory->fork( f.state->mem ), Unit{} );
        SYMSALA_CHECK_THROWS_AS( f.consume( std::move( step ),
            [ & ]( exec::State &state, Unit value ) { f.stored( state, value ); } ), exc::Error );
        SYMSALA_CHECK( f.successes.empty() && f.failures.empty() );
    } );

    subtest( "an_unproved_success_becomes_incomplete_instead_of_returning_a_value", []
    {
        QueryFailureFixture f;
        exec::StateManager states( f._stats.exec );
        auto &state = states.create( mem::State{} );
        state.path_cond.add( f.ctx.fresh( "prefix", f.ctx.bool_sort() ) );
        auto step = mem::Memory::Step< Expr >::success( f.ctx.bool_val( true ), mem::State{},
            f.ctx.bv_val( 11, 32 ) );
        f.faults.unknown = true;
        exec::MemoryTransitions transitions( states, f.queries );
        const auto arms = transitions.apply( state, std::move( step ) );

        SYMSALA_CHECK_EQUAL( arms.size(), 1u );
        const auto &error = arms[ 0 ].result.error().incomplete();
        SYMSALA_CHECK_EQUAL( error.kind, mem::IncompleteKind::SolverUnknown );
    } );

    subtest( "query_failure_preserves_the_sibling_without_reporting_an_unproved_fault", []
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

        SYMSALA_CHECK_EQUAL( arms.size(), 2u );
        const auto &error = arms[ 0 ].result.error().incomplete();
        SYMSALA_CHECK_EQUAL( error.kind, mem::IncompleteKind::SolverTimeout );
        SYMSALA_CHECK_EQUAL( error.reason, "timeout" );
        SYMSALA_CHECK( arms[ 0 ].state != &state );
        SYMSALA_CHECK( arms[ 0 ].state->path_cond.constraints().empty() );
        SYMSALA_CHECK( arms[ 1 ].state == &state );
        SYMSALA_CHECK_EQUAL( arms[ 1 ].result.value().numeral_u64(), 22u );
    } );
}

} // namespace sala::sym::test
