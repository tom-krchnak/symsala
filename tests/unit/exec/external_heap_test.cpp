#include "fixture/external_heap.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( calloc_zeroed_storage )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto policy : { AllocFail::Never, AllocFail::MayFail } )
        {
            subtest( policy == AllocFail::Never ? "never" : "may_fail", [ & ]
            {
                ExternalHeapFixture f( bits );

                f.config.alloc_failure = policy;
                const auto ptr = f.pointer_bytes();
                const auto main = f.function( "main", { ptr } );
                const auto calloc = f.heap_function( "calloc" );
                const auto result_slot = f.global( ptr );
                const auto marker = f.global( 1 );
                const auto two = f.constant( 2, ptr );
                const auto three = f.constant( 3, ptr );
                const auto one = f.constant( 1, 1 );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                f.emit( main, 0, Opcode::CALL, "flcc", { calloc, 0, two, three } );
                f.emit( main, 0, Opcode::COPY, "sc", { marker, one } );
                f.emit( main, 0, Opcode::RET );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.executor->num_states(),
                    .expected = policy == AllocFail::Never ? 1u : 2u,
                } );
                unsigned allocated = 0;
                unsigned nulls = 0;
                for ( u64 i = 0; i < f.executor->num_states(); ++i )
                {
                    const auto &state = f.state( i );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = state.status(),
                        .expected = exec::State::Status::Completed,
                    } );
                    const auto address = f.static_pointer( state, result_slot );
                    const auto heap = f.heap_records( state );
                    const auto mark = *state.statics[ marker ].numeral_u64();
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.storage( state ).read( mark ).value.numeral_u64(),
                        .expected = 1u,
                    } );
                    if ( address == 0 )
                    {
                        ++nulls;
                        SYMSALA_CHECK( heap.empty() );
                    }
                    else
                    {
                        ++allocated;
                        SYMSALA_CHECK_EQUAL( {
                            .actual = heap.size(),
                            .expected = 1u,
                        } );
                        SYMSALA_CHECK_EQUAL( {
                            .actual = heap[ 0 ].size.numeral_u64(),
                            .expected = 6u,
                        } );
                        SYMSALA_CHECK( heap[ 0 ].alive.is_true() );
                        SYMSALA_CHECK( heap[ 0 ].permissions.read && heap[ 0 ].permissions.write );
                        for ( u64 offset = 0; offset < 6; ++offset )
                        {
                            const auto byte = f.storage( state ).read( address + offset );
                            SYMSALA_CHECK( byte.initialized.is_true() );
                            SYMSALA_CHECK_EQUAL( {
                                .actual = byte.value.numeral_u64(),
                                .expected = 0u,
                            } );
                        }
                    }
                }
                SYMSALA_CHECK_EQUAL( {
                    .actual = allocated,
                    .expected = 1u,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = nulls,
                    .expected = policy == AllocFail::Never ? 0u : 1u,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( calloc_overflow )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto policy : { AllocFail::Never, AllocFail::MayFail } )
        {
            ExternalHeapFixture f( bits );

            f.config.alloc_failure = policy;
            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr } );
            const auto calloc = f.heap_function( "calloc" );
            const auto result_slot = f.global( ptr );
            const auto half_space = f.constant( u64{ 1 } << ( bits - 1 ), ptr );
            const auto two = f.constant( 2, ptr );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            f.emit( main, 0, Opcode::CALL, "flcc", { calloc, 0, half_space, two } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->num_states(),
                .expected = 1u,
            } );
            f.check_completed();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.static_pointer( f.state(), result_slot ),
                .expected = 0u,
            } );
            SYMSALA_CHECK( f.heap_records( f.state() ).empty() );
        }
    } );
}

SYMSALA_TEST( calloc_zero_product )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool first_zero : { false, true } )
        {
            ExternalHeapFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr } );
            const auto calloc = f.heap_function( "calloc" );
            const auto result_slot = f.global( ptr );
            const auto zero = f.constant( 0, ptr );
            const auto max = f.constant( f.config.layout.max(), ptr );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            f.emit( main, 0, Opcode::CALL, "flcc", { calloc, 0,
                first_zero ? zero : max, first_zero ? max : zero } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();
            SYMSALA_CHECK( f.static_pointer( f.state(), result_slot ) != 0 );
            const auto heap = f.heap_records( f.state() );
            SYMSALA_CHECK_EQUAL( {
                .actual = heap.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = heap[ 0 ].size.numeral_u64(),
                .expected = 0u,
            } );
        }
    } );
}

SYMSALA_TEST( calloc_capacity )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto policy : { AllocFail::Never, AllocFail::MayFail } )
        {
            ExternalHeapFixture f( bits );

            f.config.alloc_failure = policy;
            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr } );
            const auto calloc = f.heap_function( "calloc" );
            const auto result_slot = f.global( ptr );
            const auto marker = f.constant( 123, ptr );
            const auto max = f.constant( f.config.layout.max(), ptr );
            const auto one = f.constant( 1, ptr );
            f.emit( main, 0, Opcode::COPY, "sc", { result_slot, marker } );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            f.emit( main, 0, Opcode::CALL, "flcc", { calloc, 0, max, one } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Incomplete,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->num_states(),
                .expected = policy == AllocFail::Never ? 1u : 2u,
            } );
            unsigned incomplete = 0;
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                SYMSALA_CHECK( f.heap_records( state ).empty() );
                if ( state.status() == exec::State::Status::Incomplete )
                {
                    ++incomplete;
                    SYMSALA_CHECK_EQUAL( {
                        .actual = state.terminal->error.incomplete().kind,
                        .expected = mem::IncompleteKind::ResourceLimit,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.static_pointer( state, result_slot ),
                        .expected = 123u,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = state.frame().loc.instr,
                        .expected = 2u,
                    } );
                }
                else
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = state.status(),
                        .expected = exec::State::Status::Completed,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.static_pointer( state, result_slot ),
                        .expected = 0u,
                    } );
                }
            }
            SYMSALA_CHECK_EQUAL( {
                .actual = incomplete,
                .expected = 1u,
            } );
        }
    } );
}

SYMSALA_TEST( realloc_prefix_and_growth )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalHeapFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto realloc = f.heap_function( "realloc" );
        const auto old_slot = f.global( ptr );
        const auto result_slot = f.global( ptr );
        const auto four = f.constant( 4, ptr );
        const auto eight = f.constant( 8, ptr );
        const auto byte = f.constant( 41, 1 );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, four } );
        f.emit( main, 0, Opcode::COPY, "sl", { old_slot, 0 } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, byte } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, result_slot } );
        f.emit( main, 0, Opcode::CALL, "fllc", { realloc, 1, 0, eight } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_completed();
        const auto old = f.static_pointer( f.state(), old_slot );
        const auto replacement = f.static_pointer( f.state(), result_slot );
        SYMSALA_CHECK( old != replacement );
        SYMSALA_CHECK( !f.allocator( f.state() ).find( old )->live );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( f.state() ).find( replacement )->size,
            .expected = 8u,
        } );
        for ( u64 i = 0; i < 8; ++i )
        {
            const auto cell = f.storage( f.state() ).read( replacement + i );
            SYMSALA_CHECK_EQUAL( {
                .actual = cell.initialized.is_true(),
                .expected = i == 0,
            } );
            if ( i == 0 )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = cell.value.numeral_u64(),
                    .expected = 41u,
                } );
            }
        }
    } );
}

SYMSALA_TEST( realloc_null_and_zero )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool empty : { false, true } )
        {
            ExternalHeapFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr } );
            const auto realloc = f.heap_function( "realloc" );
            const auto result_slot = f.global( ptr );
            const auto zero = f.constant( 0, ptr );
            const auto size = f.constant( empty ? 0 : 3, ptr );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            f.emit( main, 0, Opcode::CALL, "flcc", { realloc, 0, zero, size } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();
            const auto value = f.static_pointer( f.state(), result_slot );
            if ( empty )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = value,
                    .expected = 0u,
                } );
                SYMSALA_CHECK( f.heap_records( f.state() ).empty() );
            }
            else
            {
                SYMSALA_CHECK( value != 0 );
                for ( u64 i = 0; i < 3; ++i )
                {
                    SYMSALA_CHECK( f.storage( f.state() ).read( value + i )
                        .initialized.is_false() );
                }
            }
        }
    } );
}

SYMSALA_TEST( realloc_zero_retirement )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto policy : { AllocFail::Never, AllocFail::MayFail } )
        {
            ExternalHeapFixture f( bits );

            f.config.alloc_failure = policy;
            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr, ptr } );
            const auto realloc = f.heap_function( "realloc" );
            const auto old_slot = f.global( ptr );
            const auto result_slot = f.global( ptr );
            const auto four = f.constant( 4, ptr );
            const auto zero = f.constant( 0, ptr );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 0, four } );
            f.emit( main, 0, Opcode::COPY, "sl", { old_slot, 0 } );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, result_slot } );
            f.emit( main, 0, Opcode::CALL, "fllc", { realloc, 1, 0, zero } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->num_states(),
                .expected = policy == AllocFail::Never ? 1u : 2u,
            } );
            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = exec::State::Status::Completed,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.static_pointer( state, result_slot ),
                    .expected = 0u,
                } );
                const auto old = f.static_pointer( state, old_slot );
                if ( old != 0 )
                    SYMSALA_CHECK( !f.allocator( state ).find( old )->live );
            }
        }
    } );
}

SYMSALA_TEST( realloc_failure_snapshot )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalHeapFixture f( bits );

        f.config.alloc_failure = AllocFail::MayFail;
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, 1 } );
        const auto realloc = f.heap_function( "realloc" );
        const auto old_slot = f.global( ptr );
        const auto result_slot = f.global( ptr );
        const auto four = f.constant( 4, ptr );
        const auto eight = f.constant( 8, ptr );
        const auto zero = f.constant( 0, ptr );
        const auto marker = f.constant( 123, ptr );
        const auto byte = f.constant( 41, 1 );
        const auto resize = f.block( main );
        const auto no_old = f.block( main );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, marker } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, four } );
        f.emit( main, 0, Opcode::COPY, "sl", { old_slot, 0 } );
        f.emit( main, 0, Opcode::EQUAL, "llc", { 2, 0, zero }, "u" );
        f.emit( main, 0, Opcode::BRANCH, "l", { 2 } );
        auto &branch = f.program.function_ref( main ).basic_block_ref( 0 );
        branch.push_back_successor( resize );
        branch.push_back_successor( no_old );
        f.emit( main, no_old, Opcode::RET );
        f.emit( main, resize, Opcode::STORE, "lc", { 0, byte } );
        f.emit( main, resize, Opcode::ADDRESS, "ls", { 1, result_slot } );
        f.emit( main, resize, Opcode::CALL, "fllc", { realloc, 1, 0, eight } );
        f.emit( main, resize, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 3u,
        } );
        unsigned preserved = 0;
        unsigned replaced = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            const auto old = f.static_pointer( state, old_slot );
            const auto replacement = f.static_pointer( state, result_slot );
            if ( old == 0 )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = replacement,
                    .expected = 123u,
                } );
                continue;
            }
            if ( replacement == 0 )
            {
                ++preserved;
                SYMSALA_CHECK( f.allocator( state ).find( old )->live );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.storage( state ).read( old ).value.numeral_u64(),
                    .expected = 41u,
                } );
            }
            else
            {
                ++replaced;
                SYMSALA_CHECK( !f.allocator( state ).find( old )->live );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.storage( state ).read( replacement ).value.numeral_u64(),
                    .expected = 41u,
                } );
            }
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = preserved,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = replaced,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( realloc_invalid_source )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalHeapFixture f( bits );

        f.config.alloc_failure = AllocFail::MayFail;
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto realloc = f.heap_function( "realloc" );
        const auto result_slot = f.global( ptr );
        const auto object = f.global( 4 );
        const auto marker = f.constant( 123, ptr );
        const auto size = f.constant( 8, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, marker } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, object } );
        f.emit( main, 0, Opcode::CALL, "fllc", { realloc, 0, 1, size } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::InvalidFree } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 123u,
        } );
    } );
}

SYMSALA_TEST( retired_return_buffer )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        ExternalHeapFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr } );
        const auto realloc = f.heap_function( "realloc" );
        const auto old_slot = f.global( ptr );
        const auto size = f.constant( ptr, ptr );
        const auto bigger = f.constant( 2 * ptr, ptr );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, size } );
        f.emit( main, 0, Opcode::COPY, "sl", { old_slot, 0 } );
        f.emit( main, 0, Opcode::CALL, "fllc", { realloc, 0, 0, bigger } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::UseAfterLifetime } );
        const auto old = f.static_pointer( f.state(), old_slot );
        SYMSALA_CHECK( !f.allocator( f.state() ).find( old )->live );
        const auto heap = f.heap_records( f.state() );
        SYMSALA_CHECK_EQUAL( {
            .actual = heap.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK( heap.back().alive.is_true() );
    } );
}

SYMSALA_TEST( invalid_heap_signatures )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "calloc", "realloc" } )
        {
            for ( unsigned kind = 0; kind < 4; ++kind )
            {
                subtest( name + ":" + std::to_string( kind ), [ & ]
                {
                    ExternalHeapFixture f( bits );

                    const auto ptr = f.pointer_bytes();
                    const auto main = f.function( "main", { ptr } );
                    const auto callee = kind == 0
                        ? f.external( name, { ptr, ptr } )
                        : f.external( name, { ptr, ptr, kind == 1 ? ptr - 1 : ptr } );
                    const auto result_slot = f.global( ptr );
                    const auto marker = f.constant( 123, ptr );
                    const auto zero = f.constant( 0, ptr );
                    const auto byte = f.constant( 0, 1 );
                    f.emit( main, 0, Opcode::COPY, "sc", { result_slot, marker } );
                    f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                    if ( kind == 2 )
                        f.emit( main, 0, Opcode::CALL, "flc", { callee, 0, zero } );
                    else if ( kind == 3 )
                        f.emit( main, 0, Opcode::CALL, "flcc", { callee, 0, zero, byte } );
                    else
                        f.emit( main, 0, Opcode::CALL, "flcc", { callee, 0, zero, zero } );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Incomplete,
                    } );
                    f.check_incomplete();
                    SYMSALA_CHECK( f.heap_records( f.state() ).empty() );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.static_pointer( f.state(), result_slot ),
                        .expected = 123u,
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( return_buffer_fault )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "calloc", "realloc" } )
        {
            ExternalHeapFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main" );
            const auto callee = f.heap_function( name );
            f.global( ptr );
            const auto zero = f.constant( 0, ptr );
            const auto one = f.constant( 1, ptr );
            const auto four = f.constant( 4, ptr );
            f.emit( main, 0, Opcode::CALL, "fccc", { callee, zero,
                name == "calloc" ? one : zero, four } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state().frame().loc.instr,
                .expected = 0u,
            } );
            const auto heap = f.heap_records( f.state() );
            SYMSALA_CHECK_EQUAL( {
                .actual = heap.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK( heap[ 0 ].alive.is_true() );
        }
    } );
}

} // namespace sala::sym::test
