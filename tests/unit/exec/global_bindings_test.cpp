#include "exec/fixture/global_bindings.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( global_address_tables_are_shared_across_forks )
{
    const std::array binding_counts = { 0u, 1u, 257u };

    for_subtests( combinations( pointer_widths, binding_counts ),
        [ & ]( const u32 bits, const u32 count )
    {
        GlobalBindingsFixture f( bits );
        auto &parent = f.create( count );
        auto &child = f.states.fork( parent );

        SYMSALA_CHECK_TYPE( const exec::GlobalBindings &, parent.globals() );
        SYMSALA_CHECK_TYPE( const std::vector< Expr > &, ( parent.globals().constants ) );
        SYMSALA_CHECK_TYPE( ref< const exec::GlobalBindings >, parent.global_bindings );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.global_bindings,
            .expected = parent.global_bindings
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.globals().constants.data(),
            .expected = parent.globals().constants.data()
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.globals().statics.data(),
            .expected = parent.globals().statics.data()
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.globals().constants.size(),
            .expected = count
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.globals().statics.size(),
            .expected = count
        } );
    } );
}

SYMSALA_TEST( shared_global_addresses_keep_independent_memory_contents )
{
    const std::array promotions = { false, true };
    const std::array arrays = { false, true };

    for_subtests( combinations( pointer_widths, promotions, arrays ),
        [ & ]( const u32 bits, const bool symbolic, const bool array )
    {
        GlobalBindingsFixture f( bits );
        auto &parent = f.create( 1 );
        if ( symbolic )
            f.allocator( parent ).promote( f.ctx, f.memory.layout() );
        if ( array )
            f.storage( parent ).promote();

        const auto address = parent.globals().statics.at( 0 );
        f.store( parent, address, 17 );
        auto &child = f.states.fork( parent );
        f.store( child, address, 41 );

        SYMSALA_CHECK_EQUAL( {
            .actual = parent.global_bindings,
            .expected = child.global_bindings
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( parent, address ),
            .expected = 17u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( child, address ),
            .expected = 41u
        } );
        f.store( parent, address, 23 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( child, address ),
            .expected = 41u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( parent, address ),
            .expected = 23u
        } );
    } );
}

SYMSALA_TEST( releasing_global_bindings_preserves_siblings_and_observer_access )
{
    using Status = exec::State::Status;
    const std::array terminal_statuses = { Status::Completed, Status::Aborted,
        Status::Error, Status::Incomplete, Status::Infeasible };

    for_subtests( combinations( pointer_widths, terminal_statuses ),
        [ & ]( const u32 bits, const Status status )
    {
        u32 observed = 0;
        GlobalBindingsFixture f( bits, [ & ]( const exec::State &state )
        {
            ++observed;
            SYMSALA_CHECK( state.global_bindings != nullptr );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.globals().constants.size(),
                .expected = 1u
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.globals().statics.size(),
                .expected = 1u
            } );
        } );

        auto &parent = f.create( 1 );
        auto &child = f.states.fork( parent );
        std::weak_ptr< const exec::GlobalBindings > lifetime = parent.global_bindings;
        const auto address = child.globals().statics.at( 0 );
        const auto parent_id = parent.id, child_id = child.id;

        f.states.set_status( parent, status );
        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.find( parent_id ),
            .expected = nullptr
        } );
        SYMSALA_CHECK( !lifetime.expired() );
        SYMSALA_CHECK( child.global_bindings != nullptr );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( child, address ),
            .expected = 0u
        } );

        f.states.set_status( child, status );
        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.find( child_id ),
            .expected = nullptr
        } );
        SYMSALA_CHECK( lifetime.expired() );
        SYMSALA_CHECK_EQUAL( {
            .actual = observed,
            .expected = 2u
        } );
    } );
}

SYMSALA_TEST( covered_state_reclamation_preserves_explicit_owning_copies )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        GlobalBindingsFixture f( bits );
        auto &parent = f.create( 1 );
        auto copy = parent;
        std::weak_ptr< const exec::GlobalBindings > lifetime = parent.global_bindings;
        const auto address = parent.globals().constants.at( 0 );
        const auto parent_id = parent.id;

        f.states.set_status( parent, exec::State::Status::Covered );
        f.states.reclaim_terminal_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.find( parent_id ),
            .expected = nullptr
        } );
        SYMSALA_CHECK( copy.global_bindings != nullptr );

        f.states.reset();
        SYMSALA_CHECK( !lifetime.expired() );
        SYMSALA_CHECK( copy.globals().constants.at( 0 ).identical( address ) );

        copy.global_bindings.reset();
        SYMSALA_CHECK( lifetime.expired() );
        SYMSALA_CHECK( copy.globals().constants.empty() );
    } );
}

SYMSALA_TEST( initializer_forks_share_bindings_and_reset_publishes_new_tables )
{
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS };

    for_subtests( combinations( pointer_widths, strategies ),
        [ & ]( const u32 bits, const search::Strategy strategy )
    {
        GlobalProgramFixture f( bits );
        f.config.search.strategy = strategy;
        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u
        } );
        const auto previous = f.state( 0 ).global_bindings;
        SYMSALA_CHECK( previous != nullptr );
        SYMSALA_CHECK_EQUAL( {
            .actual = previous,
            .expected = f.state( 1 ).global_bindings
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = previous->constants.size(),
            .expected = 2u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = previous->statics.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.global_value( f.state( 0 ) ),
            .expected = 17u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.global_value( f.state( 1 ) ),
            .expected = 41u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->find_live_state( 0 ),
            .expected = nullptr
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->find_live_state( 1 ),
            .expected = nullptr
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted
        } );
        SYMSALA_CHECK( f.state( 0 ).global_bindings != previous );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state( 0 ).global_bindings,
            .expected = f.state( 1 ).global_bindings
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.global_value( f.state( 0 ) ),
            .expected = 17u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.global_value( f.state( 1 ) ),
            .expected = 41u
        } );
    } );
}

SYMSALA_TEST( startup_binding_failure_keeps_completed_addresses )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        ExecutorFixture f( bits );
        const auto main = f.function();
        f.constant( 42, 1 );
        f.global( 1 );
        f.global( f.config.layout.max() );
        f.emit( main, 0, Opcode::RET );

        SYMSALA_CHECK_THROWS_AS( exc::ExecError, f.run() );
        f.check_incomplete( { .expected = mem::IncompleteKind::ResourceLimit } );
        const auto &state = f.state();
        SYMSALA_CHECK( state.global_bindings != nullptr );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.globals().constants.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.globals().statics.size(),
            .expected = 1u
        } );

        const auto address = state.globals().constants.at( 0 ).numeral_u64();
        SYMSALA_CHECK( address.has_value() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.storage( state ).read( *address ).value.numeral_u64(),
            .expected = 42u
        } );
    } );
}

SYMSALA_TEST( absent_global_bindings_are_empty )
{
    exec::State state( 0, {} );

    SYMSALA_CHECK_EQUAL( {
        .actual = state.global_bindings,
        .expected = nullptr
    } );
    SYMSALA_CHECK( state.globals().constants.empty() );
    SYMSALA_CHECK( state.globals().statics.empty() );

    SYMSALA_CHECK_THROWS_AS( std::out_of_range,
        state.globals().constants.at( 0 ) );
    SYMSALA_CHECK_THROWS_AS( std::out_of_range,
        state.globals().statics.at( 0 ) );
}

} // namespace sala::sym::test
