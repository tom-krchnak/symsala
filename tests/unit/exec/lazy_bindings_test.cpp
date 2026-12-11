#include "exec/fixture/lazy_bindings.hpp"
#include "fixture/combinations.hpp"

#include <stdexcept>


namespace sala::sym::test
{

SYMSALA_TEST( binding_materialization_is_on_use_and_cached )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        LazyBindingsFixture f( bits );
        auto bindings = f.bindings( { 1, 5, 9, 13 } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 0u
        } );
        const auto first = bindings->local_address( 1 );
        SYMSALA_CHECK_EQUAL( {
            .actual = *first.numeral_u64(),
            .expected = 9u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first.width(),
            .expected = bits
        } );
        SYMSALA_CHECK( &first.ctx() == &f.ctx );
        SYMSALA_CHECK( first.identical( bindings->local_address( 1 ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 1u
        } );
        SYMSALA_CHECK_THROWS_AS( std::out_of_range, bindings->local_address( 3 ) );
        exec::Frame frame{ .bindings = bindings };
        SYMSALA_CHECK_EQUAL( {
            .actual = frame.locals().size(),
            .expected = 3u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 3u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = *frame.params()[ 0 ].numeral_u64(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 4u
        } );
    } );
}

SYMSALA_TEST( shared_and_copied_binding_caches_preserve_values )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        LazyBindingsFixture f( bits );
        auto bindings = f.bindings( { 1, 5, 9 } );
        exec::Frame frame{ .bindings = bindings };
        auto sibling = frame;
        const auto original = frame.local_address( 0 );
        SYMSALA_CHECK( sibling.local_address( 0 ).identical( original ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 1u
        } );
        auto copy = make_ref< exec::FrameBindings >( *bindings );
        copy->set_local( 0, f.ctx.bv_zero( bits ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = *copy->local_address( 0 ).numeral_u64(),
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = *frame.local_address( 0 ).numeral_u64(),
            .expected = 5u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = *copy->local_address( 1 ).numeral_u64(),
            .expected = 9u
        } );
        exec::FrameBindings assigned;
        assigned = *bindings;
        SYMSALA_CHECK_EQUAL( {
            .actual = *assigned.local_address( 1 ).numeral_u64(),
            .expected = 9u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( identical_numeric_bases_keep_distinct_contexts )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        LazyBindingsFixture first( bits );
        LazyBindingsFixture second( bits );
        auto a = first.bindings( { 1, 5 } );
        auto b = second.bindings( { 1, 5 } );
        SYMSALA_CHECK( &a->local_address( 0 ).ctx() == &first.ctx );
        SYMSALA_CHECK( &b->local_address( 0 ).ctx() == &second.ctx );
    } );
}

SYMSALA_TEST( numeric_batch_allocates_all_objects_before_binding_use )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        LazyBindingsFixture f( bits );
        const std::vector< u64 > sizes = { 4, 8, 1, 4 };
        auto eager = f.memory.initial();
        std::vector< Expr > eager_addresses;
        std::vector< u64 > bases;
        SYMSALA_CHECK( f.memory.allocate_stack_batch( f.state, 1, sizes, bases ) );
        SYMSALA_CHECK( f.memory.allocate_stack_batch( eager, 1, sizes, eager_addresses ) );
        auto bindings = f.bindings( bases );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 0u
        } );
        const auto &ledger = mem::memory_data( f.state ).allocator;
        const auto &old = mem::memory_data( eager ).allocator;
        SYMSALA_CHECK_EQUAL( {
            .actual = ledger.size(),
            .expected = sizes.size()
        } );
        for ( u64 i = 0; i < sizes.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = bases[ i ],
                .expected = *eager_addresses[ i ].numeral_u64()
            } );
            const auto object = ledger.find( bases[ i ] );
            const auto before = old.find( bases[ i ] );
            SYMSALA_CHECK( object && before );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->id,
                .expected = before->id
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = object->size,
                .expected = sizes[ i ]
            } );
            SYMSALA_CHECK( !ledger.check_access( bases[ i ], sizes[ i ], mem::AccessKind::Read ) );
            SYMSALA_CHECK( ledger.check_access( bases[ i ], sizes[ i ] + 1, mem::AccessKind::Read ) );
        }
        f.state = f.memory.retire_scope( std::move( f.state ), 1 );
        SYMSALA_CHECK( mem::memory_data( f.state ).allocator.check_access(
            bases[ 2 ], 1, mem::AccessKind::Read ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = *bindings->local_address( 1 ).numeral_u64(),
            .expected = bases[ 2 ]
        } );
    } );
}

SYMSALA_TEST( numeric_batch_failure_preserves_state_and_output )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        LazyBindingsFixture f( bits );
        const std::vector< u64 > sizes = { 4, f.memory.layout().max() };
        std::vector< u64 > bases = { 123 };
        SYMSALA_CHECK( !f.memory.allocate_stack_batch( f.state, 1, sizes, bases ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = bases.size(),
            .expected = 1u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bases[ 0 ],
            .expected = 123u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = mem::memory_data( f.state ).allocator.size(),
            .expected = 0u
        } );
        const std::vector< u64 > small = { 4 };
        SYMSALA_CHECK( !f.memory.allocate_stack_batch( f.state, 0, small, bases ) );
        SYMSALA_CHECK( f.memory.allocate_stack_batch( f.state, 1, small, bases ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = bases[ 0 ],
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( binding_counts_do_not_materialize_addresses )
{
    const std::array counts = { std::pair{ 0u, 0u }, std::pair{ 0u, 3u },
        std::pair{ 3u, 0u }, std::pair{ 2u, 4u } };

    for_subtests( combinations( pointer_widths, counts ),
        [ & ]( const u32 bits, const auto &count )
    {
        const auto [ locals, parameters ] = count;
        LazyBindingsFixture f( bits );
        const std::vector< u64 > bases( locals + parameters, 1 );
        auto bindings = f.bindings( bases, parameters );

        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->local_count(),
            .expected = locals
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->parameter_count(),
            .expected = parameters
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bindings->materialized_count(),
            .expected = 0u
        } );

        exec::FrameBindings eager;
        eager.reserve( parameters, locals );
        for ( u32 i = 0; i < locals; ++i )
            eager.add_local( f.ctx.bv_one( bits ) );
        for ( u32 i = 0; i < parameters; ++i )
            eager.add_parameter( f.ctx.bv_one( bits ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = eager.local_count(),
            .expected = locals
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = eager.parameter_count(),
            .expected = parameters
        } );
    } );
}

} // namespace sala::sym::test
