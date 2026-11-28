#include "fixture/path_fixed_store.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( derived_address_pages )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 3 );
        const auto offset = f.address();
        const auto destination = base + offset;
        f.state->path_cond.add( offset == f.pointer( 1 ) );
        const auto constraints = f.state->path_cond.constraints().size();
        const auto instruction = f.state->frame().loc.instr;

        const auto outcomes = f.memory.store(
            *f.state, destination, 1, f.ctx.bv_val( 41, 8 ) );

        const auto &state = f.check_single_success( outcomes );
        SYMSALA_CHECK( f.storage( state ).is_pages() );
        SYMSALA_CHECK( f.allocator( state ).is_concrete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.models,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.path_cond.constraints().size(),
            .expected = constraints,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = state.frame().loc.instr,
            .expected = instruction,
        } );
        for ( u64 i = 0; i < 3; ++i )
        {
            f.check_byte( state, {
                .actual = f.byte_at( state, base + f.pointer( i ) ),
                .expected = { f.ctx.bv_val( i == 1 ? 41 : 0, 8 ), f.ctx.TRUE },
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_metadata )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto prefix = f.address();
        f.state->path_cond.add( prefix == f.pointer( 8 ) );
        const auto allocated = f.memory.allocate( *f.state, { .size = prefix } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocated.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( allocated[ 0 ].result.has_value() );
        const auto base = f.allocate( 2 );
        const auto destination = f.address();
        f.state->path_cond.add( destination == base );

        const auto outcomes = f.memory.store(
            *f.state, destination, 1, f.ctx.bv_val( 41, 8 ) );

        const auto &state = f.check_single_success( outcomes );
        SYMSALA_CHECK( f.allocator( state ).is_symbolic() );
        SYMSALA_CHECK( f.storage( state ).is_array() );
        // The destination is concrete even though the allocator and the older
        // array roots remain symbolic: this read is constant without the path.
        SYMSALA_CHECK_EQUAL( {
            .actual = f.byte_at( state, f.pointer( 9 ) ).value.simplify().numeral_u64(),
            .expected = 41u,
        } );
        f.check_byte( state, {
            .actual = f.byte_at( state, f.pointer( 10 ) ),
            .expected = { f.ctx.bv_zero( 8 ), f.ctx.TRUE },
        } );
    } );
}

SYMSALA_TEST( symbolic_value )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 1 );
        const auto destination = f.address();
        const auto value = f.ctx.fresh( "value", f.ctx.bv_sort( 8 ) );
        f.state->path_cond.add( destination == base );

        const auto outcomes = f.memory.store( *f.state, destination, 1, value );

        const auto &state = f.check_single_success( outcomes );
        SYMSALA_CHECK( f.storage( state ).is_pages() );
        f.check_byte( state, {
            .actual = f.byte_at( state, base ),
            .expected = { value, f.ctx.TRUE },
        } );
        f.check_possible( state, value == f.ctx.bv_val( 11, 8 ) );
        f.check_possible( state, value == f.ctx.bv_val( 22, 8 ) );
    } );
}

SYMSALA_TEST( multiple_aliases )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 2 );
        const auto other = base + f.pointer( 1 );
        const auto destination = f.address();
        f.state->path_cond.add( destination == base || destination == other );

        const auto outcomes = f.memory.store(
            *f.state, destination, 1, f.ctx.bv_val( 41, 8 ) );

        const auto &state = f.check_single_success( outcomes );
        SYMSALA_CHECK( f.storage( state ).is_array() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.models,
            .expected = 1u,
        } );
        for ( const auto &target : { base, other } )
        {
            f.check_byte( state, {
                .actual = f.byte_at( state, target ),
                .expected = {
                    ite( destination == target, f.ctx.bv_val( 41, 8 ), f.ctx.bv_zero( 8 ) ),
                    f.ctx.TRUE,
                },
            } );
            f.check_possible( state, destination == target );
        }
    } );
}

SYMSALA_TEST( empty_path )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 2 );
        const auto choose_first = f.ctx.fresh( "choose_first", f.ctx.bool_sort() );
        const auto destination = ite( choose_first, base, base + f.pointer( 1 ) );

        const auto outcomes = f.memory.store(
            *f.state, destination, 1, f.ctx.bv_val( 41, 8 ) );

        const auto &state = f.check_single_success( outcomes );
        SYMSALA_CHECK( f.storage( state ).is_array() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.models,
            .expected = 0u,
        } );
        f.check_byte( state, {
            .actual = f.byte_at( state, base ),
            .expected = {
                ite( choose_first, f.ctx.bv_val( 41, 8 ), f.ctx.bv_zero( 8 ) ),
                f.ctx.TRUE,
            },
        } );
        f.check_possible( state, choose_first );
        f.check_possible( state, !choose_first );
    } );
}

SYMSALA_TEST( constant_addresses )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool expression : { false, true } )
        {
            subtest( expression ? "constant_expression" : "literal", [ & ]
            {
                PathFixedStoreFixture f( bits );

                const auto base = f.allocate( 1 );
                auto destination = base;
                if ( expression )
                {
                    const auto offset = f.address();
                    destination = base + ( offset - offset );
                }
                f.state->path_cond.add( f.ctx.fresh( "path", f.ctx.bool_sort() ) );

                const auto outcomes = f.memory.store( *f.state, destination,
                    1, f.ctx.bv_val( 41, 8 ) );

                const auto &state = f.check_single_success( outcomes );
                SYMSALA_CHECK( f.storage( state ).is_pages() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.faults.models,
                    .expected = 0u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.faults.checks,
                    .expected = 1u,
                } );
                f.check_byte( state, {
                    .actual = f.byte_at( state, base ),
                    .expected = { f.ctx.bv_val( 41, 8 ), f.ctx.TRUE },
                } );
            } );
        }
    } );
}

SYMSALA_TEST( unknown_fallback )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const u32 query : { 1u, 2u } )
        {
            for ( const auto &reason : { "injected unknown", "timeout" } )
            {
                subtest( std::to_string( query ) + ":" + reason, [ & ]
                {
                    PathFixedStoreFixture f( bits );

                    const auto base = f.allocate( 1 );
                    const auto destination = f.address();
                    f.state->path_cond.add( destination == base );
                    f.faults.reason = reason;
                    f.faults.unknown_at = f.faults.checks + query;

                    const auto outcomes = f.memory.store( *f.state, destination,
                        1, f.ctx.bv_val( 41, 8 ) );

                    const auto &state = f.check_single_success( outcomes );
                    SYMSALA_CHECK( f.storage( state ).is_array() );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.faults.models,
                        .expected = query == 1 ? 0u : 1u,
                    } );
                    SYMSALA_CHECK( f.faults.checks > *f.faults.unknown_at );
                    f.check_byte( state, {
                        .actual = f.byte_at( state, base ),
                        .expected = { f.ctx.bv_val( 41, 8 ), f.ctx.TRUE },
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( backend_failure_fallback )
{
    struct Site
    {
        QueryStage stage;
        u32 skip;
        const char *name;
    };
    const Site sites[] = {
        { QueryStage::Reset, 0, "sampling_reset" },
        { QueryStage::PrepareTerms, 0, "sampling_terms" },
        { QueryStage::Model, 0, "sampling_model" },
        { QueryStage::Eval, 0, "sampling_eval" },
        { QueryStage::Reset, 1, "proof_reset" },
        { QueryStage::Make, 0, "proof_equality" },
        { QueryStage::Make, 1, "proof_negation" },
    };

    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto &site : sites )
        {
            for ( const auto kind : { exec::QueryFailureKind::Unsupported,
                    exec::QueryFailureKind::Failure } )
            {
                subtest( std::string( site.name ) + ":" + std::to_string( int( kind ) ), [ & ]
                {
                    PathFixedStoreFixture f( bits );

                    const auto base = f.allocate( 1 );
                    const auto destination = f.address();
                    f.state->path_cond.add( destination == base );
                    f.faults.stage = site.stage;
                    f.faults.skip = site.skip;
                    f.faults.kind = kind;

                    const auto outcomes = f.memory.store( *f.state, destination,
                        1, f.ctx.bv_val( 41, 8 ) );

                    const auto &state = f.check_single_success( outcomes );
                    SYMSALA_CHECK( f.storage( state ).is_array() );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.faults.stage,
                        .expected = QueryStage::None,
                    } );
                    f.check_byte( state, {
                        .actual = f.byte_at( state, base ),
                        .expected = { f.ctx.bv_val( 41, 8 ), f.ctx.TRUE },
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( conditional_enables )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 1 );
        const auto destination = f.address();
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        f.state->path_cond.add( destination == base );

        const auto outcomes = f.memory.store( *f.state, destination,
            f.ctx.bv_val( 41, 8 ), f.spec( enable ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EXPR( f.owner.solvers(), {
            .actual = outcomes[ 0 ].guard || outcomes[ 1 ].guard,
            .expected = f.ctx.TRUE,
        } );
        SYMSALA_CHECK_EXPR( f.owner.solvers(), {
            .actual = outcomes[ 0 ].guard && outcomes[ 1 ].guard,
            .expected = f.ctx.FALSE,
        } );
        for ( const auto &outcome : outcomes )
        {
            SYMSALA_CHECK( outcome.result.has_value() );
            SYMSALA_CHECK( f.storage( *outcome.state ).is_pages() );
            f.check_byte( *outcome.state, {
                .actual = f.byte_at( *outcome.state, base ),
                .expected = {
                    ite( enable, f.ctx.bv_val( 41, 8 ), f.ctx.bv_zero( 8 ) ),
                    f.ctx.TRUE,
                },
            } );
        }
    } );
}

SYMSALA_TEST( disabled_store )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 1 );
        const auto destination = f.address();
        f.state->path_cond.add( destination == f.pointer( 0 ) );

        const auto outcomes = f.memory.store( *f.state, destination,
            f.ctx.bv_val( 41, 8 ), f.spec( f.ctx.FALSE ) );

        const auto &state = f.check_single_success( outcomes );
        SYMSALA_CHECK( f.storage( state ).is_pages() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.models,
            .expected = 0u,
        } );
        f.check_byte( state, {
            .actual = f.byte_at( state, base ),
            .expected = { f.ctx.bv_zero( 8 ), f.ctx.TRUE },
        } );
    } );
}

SYMSALA_TEST( memory_faults )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto kind : { mem::FaultKind::InvalidAccess, mem::FaultKind::UseAfterLifetime,
                mem::FaultKind::PermissionDenied, mem::FaultKind::Misaligned } )
        {
            subtest( std::to_string( int( kind ) ), [ & ]
            {
                PathFixedStoreFixture f( bits );

                const auto base = f.allocate( 2,
                    { .write = kind != mem::FaultKind::PermissionDenied } );
                const auto destination = f.address();
                auto target = base;
                auto spec = f.spec( f.ctx.TRUE );
                if ( kind == mem::FaultKind::InvalidAccess )
                    target = f.pointer( 0 );
                if ( kind == mem::FaultKind::UseAfterLifetime )
                    f.check_single_success( f.memory.deallocate( *f.state, base ) );
                if ( kind == mem::FaultKind::Misaligned )
                    spec.access.alignment = 2;
                f.state->path_cond.add( destination == target );

                const auto outcomes = f.memory.store( *f.state, destination,
                    f.ctx.bv_val( 41, 8 ), spec );

                SYMSALA_CHECK_EQUAL( {
                    .actual = outcomes.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK( !outcomes[ 0 ].result.has_value() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = outcomes[ 0 ].result.error().fault().kind,
                    .expected = kind,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.faults.models,
                    .expected = 1u,
                } );
                SYMSALA_CHECK( f.storage( *outcomes[ 0 ].state ).is_pages() );
                f.check_byte( *outcomes[ 0 ].state, {
                    .actual = f.byte_at( *outcomes[ 0 ].state, base ),
                    .expected = { f.ctx.bv_zero( 8 ), f.ctx.TRUE },
                } );
            } );
        }
    } );
}

SYMSALA_TEST( malformed_operands )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool wrong_pointer : { false, true } )
        {
            subtest( wrong_pointer ? "pointer_width" : "value_width", [ & ]
            {
                PathFixedStoreFixture f( bits );

                const auto base = f.allocate( 1 );
                const auto destination = f.ctx.fresh( "address",
                    f.ctx.bv_sort( wrong_pointer ? bits / 2 : bits ) );
                const auto value = f.ctx.bv_val( 41, wrong_pointer ? 8 : 16 );
                f.state->path_cond.add( destination == f.ctx.bv_val( 1, destination.width() ) );

                const auto outcomes = f.memory.store( *f.state, destination, 1, value );

                SYMSALA_CHECK_EQUAL( {
                    .actual = outcomes.size(),
                    .expected = 1u,
                } );
                SYMSALA_CHECK( !outcomes[ 0 ].result.has_value() );
                SYMSALA_CHECK_EQUAL( {
                    .actual = outcomes[ 0 ].result.error().incomplete().kind,
                    .expected = mem::IncompleteKind::Unsupported,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.faults.models,
                    .expected = 0u,
                } );
                f.check_byte( *outcomes[ 0 ].state, {
                    .actual = f.byte_at( *outcomes[ 0 ].state, base ),
                    .expected = { f.ctx.bv_zero( 8 ), f.ctx.TRUE },
                } );
            } );
        }
    } );
}

SYMSALA_TEST( unsatisfiable_path )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 1 );
        const auto destination = f.address();
        f.state->path_cond.add( destination == base );
        f.state->path_cond.add( f.ctx.FALSE );

        const auto outcomes = f.memory.store(
            *f.state, destination, 1, f.ctx.bv_val( 41, 8 ) );

        SYMSALA_CHECK( outcomes.empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->status(),
            .expected = exec::State::Status::Infeasible,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.faults.models,
            .expected = 0u,
        } );
        SYMSALA_CHECK( f.storage( *f.state ).is_pages() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.byte_at( *f.state, base ).value.numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( store_query_failures )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        PathFixedStoreFixture f( bits );

        const auto base = f.allocate( 1 );
        const auto destination = f.address();
        f.state->path_cond.add( destination == base );
        f.faults.unknown = true;

        const auto outcomes = f.memory.store(
            *f.state, destination, 1, f.ctx.bv_val( 41, 8 ) );

        SYMSALA_CHECK( !outcomes.empty() );
        f.faults.unknown = false;
        for ( const auto &outcome : outcomes )
        {
            SYMSALA_CHECK( !outcome.result.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = outcome.result.error().incomplete().kind,
                .expected = mem::IncompleteKind::SolverUnknown,
            } );
            SYMSALA_CHECK( f.storage( *outcome.state ).is_pages() );
            f.check_byte( *outcome.state, {
                .actual = f.byte_at( *outcome.state, base ),
                .expected = { f.ctx.bv_zero( 8 ), f.ctx.TRUE },
            } );
        }
    } );
}

} // namespace sala::sym::test
