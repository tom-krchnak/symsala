#include "fixture/combinations.hpp"
#include "trace/fixture/memory_capture.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( trace_materializes_only_the_bounded_variable_prefix )
{
    const std::array cases = {
        TraceCaptureCase{ "no-memory", std::vector< u64 >( 1024, 1 ),
            std::vector< u64 >( 1024, 1 ), 0, 0, 0 },
        TraceCaptureCase{ "one-byte", std::vector< u64 >( 1024, 4 ),
            std::vector< u64 >( 1024, 4 ), 1, 1, 0 },
        TraceCaptureCase{ "eight-variables", std::vector< u64 >( 1024, 1 ),
            std::vector< u64 >( 1024, 1 ), 64, 8, 0 },
        TraceCaptureCase{ "parameters-only", {},
            std::vector< u64 >( 1024, 1 ), 64, 0, 8 },
        TraceCaptureCase{ "mixed", { 1, 1, 1 },
            std::vector< u64 >( 1024, 1 ), 64, 3, 5 },
        TraceCaptureCase{ "byte-boundary", { 1, 1 },
            std::vector< u64 >( 1024, 1 ), 3, 2, 1 },
        TraceCaptureCase{ "zero-size", std::vector< u64 >( 9, 0 ),
            std::vector< u64 >( 1024, 1 ), 64, 8, 0 },
        TraceCaptureCase{ "large-variable", { 512 },
            std::vector< u64 >( 1024, 1 ), 256, 1, 0 },
        TraceCaptureCase{ "mixed-sizes", { 0, 3, 1 }, { 2, 5 }, 6, 3, 1 },
        TraceCaptureCase{ "empty", {}, {}, 64, 0, 0 }
    };

    for_subtests( combinations( pointer_widths, cases ),
        [ & ]( const u32 bits, const TraceCaptureCase &entry )
    {
        TraceCaptureFixture f( bits, entry.locals, entry.parameters );
        f.enable( 100, entry.bytes );
        Program program( f.program );
        const auto shared = f.target.mem;
        const auto *backing = &mem::memory_data( std::as_const( f.target.mem ) );

        trace::Recorder recorder( f.config.trace, program, "dfs" );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.bindings->materialized_count(),
            .expected = 0u
        } );

        for ( u32 event = 0; event < 5; ++event )
        {
            recorder.selected( f.target, 0 );
            SYMSALA_CHECK( !recorder.error() );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.bindings->materialized_count(),
                .expected = entry.captured_locals + entry.captured_parameters
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = &mem::memory_data( std::as_const( f.target.mem ) ),
                .expected = backing
            } );
        }

        recorder.finish( "exhausted", Statistics{} );
        const auto records = f.records();
        SYMSALA_CHECK_EQUAL( {
            .actual = records.size(),
            .expected = 7u
        } );

        for ( const auto &record : records )
        {
            if ( !trace_type( record, "select" ) )
                continue;

            const auto &memory = record.at( "memory" ).as_object();
            if ( entry.bytes == 0 )
            {
                SYMSALA_CHECK( !memory.contains( "variables" ) );
                continue;
            }

            const auto &variables = memory.at( "variables" ).as_array();
            SYMSALA_CHECK_EQUAL( {
                .actual = variables.size(),
                .expected = entry.captured_locals + entry.captured_parameters
            } );

            u64 remaining = entry.bytes;
            for ( u32 i = 0; i < variables.size(); ++i )
            {
                const bool local = i < entry.captured_locals;
                const auto index = local ? i : i - entry.captured_locals;
                const auto size = local ? entry.locals[ index ] : entry.parameters[ index ];
                const auto base = TraceCaptureFixture::base(
                    local ? entry.parameters.size() + index : index );
                const auto &variable = variables[ i ].as_object();
                const auto &cells = variable.at( "cells" ).as_array();
                const auto count = std::min( size, remaining );

                SYMSALA_CHECK_EQUAL( {
                    .actual = variable.at( "role" ).as_string(),
                    .expected = local ? "local" : "parameter"
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = variable.at( "index" ).as_int64(),
                    .expected = index
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = variable.at( "address" ).as_string(),
                    .expected = std::to_string( base )
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = cells.size(),
                    .expected = count
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = variable.at( "truncated" ).as_bool(),
                    .expected = size > count
                } );

                if ( !cells.empty() )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = cells.front().as_int64(),
                        .expected = ( local ? 0x40u : 0x80u ) + index
                    } );
                    for ( u64 byte = 1; byte < cells.size(); ++byte )
                        SYMSALA_CHECK( cells[ byte ].is_null() );
                }

                remaining -= count;
            }
        }
    } );
}

SYMSALA_TEST( trace_capture_respects_definition_and_binding_counts )
{
    const std::array definitions = { 0u, 3u };
    const std::array bindings = { 0u, 1u, 16u };
    const std::array warmed = { false, true };

    for_subtests( combinations( pointer_widths, definitions, bindings, warmed ),
        [ & ]( const u32 bits, const u32 defined, const u32 bound, const bool warm )
    {
        const std::vector< u64 > sizes( defined, 1 );
        TraceCaptureFixture f( bits, sizes, sizes );
        f.bind( bound, bound );
        if ( warm )
        {
            (void) f.bindings->locals();
            (void) f.bindings->params();
        }

        f.enable( 100, 64 );
        Program program( f.program );
        trace::Recorder recorder( f.config.trace, program, "dfs" );

        recorder.selected( f.target, 0 );
        recorder.finish( "exhausted", Statistics{} );
        SYMSALA_CHECK( !recorder.error() );

        const auto count = std::min( defined, bound );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.bindings->materialized_count(),
            .expected = 2 * ( warm ? bound : count )
        } );
        const auto records = f.records();
        const auto &variables = records[ 1 ].at( "memory" ).as_object()
            .at( "variables" ).as_array();
        SYMSALA_CHECK_EQUAL( {
            .actual = variables.size(),
            .expected = 2 * count
        } );

        for ( u32 i = 0; i < variables.size(); ++i )
        {
            const bool local = i < count;
            const auto &variable = variables[ i ].as_object();
            SYMSALA_CHECK_EQUAL( {
                .actual = variable.at( "role" ).as_string(),
                .expected = local ? "local" : "parameter"
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = variable.at( "index" ).as_int64(),
                .expected = local ? i : i - count
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_trace_addresses_consume_only_the_variable_budget )
{
    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        const std::vector< u64 > sizes( 1024, 1 );
        TraceCaptureFixture f( bits, sizes, sizes );
        f.bindings->set_local( 0, f.ctx.fresh( "address", f.ctx.bv_sort( bits ) ) );
        f.enable( 100, 1 );
        Program program( f.program );
        trace::Recorder recorder( f.config.trace, program, "dfs" );

        recorder.selected( f.target, 0 );
        recorder.selected( f.target, 0 );
        recorder.finish( "exhausted", Statistics{} );
        SYMSALA_CHECK( !recorder.error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.bindings->materialized_count(),
            .expected = 2u
        } );

        const auto records = f.records();
        const auto &variables = records[ 1 ].at( "memory" ).as_object()
            .at( "variables" ).as_array();
        SYMSALA_CHECK_EQUAL( {
            .actual = variables.size(),
            .expected = 2u
        } );

        const auto &symbolic = variables[ 0 ].as_object();
        SYMSALA_CHECK_EQUAL( {
            .actual = symbolic.at( "capture" ).as_string(),
            .expected = "symbolic address"
        } );
        SYMSALA_CHECK( symbolic.at( "address" ).is_object() );
        SYMSALA_CHECK( !symbolic.contains( "cells" ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = variables[ 1 ].as_object().at( "cells" ).as_array().size(),
            .expected = 1u
        } );
    } );
}

SYMSALA_TEST( trace_without_page_backing_leaves_bindings_lazy )
{
    const std::array released = { false, true };

    for_subtests( combinations( pointer_widths, released ),
        [ & ]( const u32 bits, const bool release )
    {
        const std::vector< u64 > sizes( 1024, 1 );
        TraceCaptureFixture f( bits, sizes, sizes );
        if ( release )
            f.target.mem = {};
        else
            f.storage( f.target ).promote();

        f.enable( 100, 64 );
        Program program( f.program );
        trace::Recorder recorder( f.config.trace, program, "dfs" );

        recorder.selected( f.target, 0 );
        recorder.finish( "exhausted", Statistics{} );
        SYMSALA_CHECK( !recorder.error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.bindings->materialized_count(),
            .expected = 0u
        } );

        const auto records = f.records();
        const auto &memory = records[ 1 ].at( "memory" ).as_object();
        SYMSALA_CHECK( !memory.contains( "variables" ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = memory.at( "storage" ).as_string(),
            .expected = release ? "released" : "array"
        } );
    } );
}

SYMSALA_TEST( skipped_and_post_budget_trace_events_leave_bindings_lazy )
{
    const std::array skipped = { false, true };

    for_subtests( combinations( pointer_widths, skipped ),
        [ & ]( const u32 bits, const bool skip )
    {
        const std::vector< u64 > sizes( 1024, 1 );
        TraceCaptureFixture f( bits, sizes, sizes );
        f.enable( 1, 64 );
        f.config.trace.skip_events = skip ? 1 : 0;
        Program program( f.program );
        trace::Recorder recorder( f.config.trace, program, "dfs" );
        if ( !skip )
        {
            exec::State empty( 1, {} );
            recorder.created( empty );
        }

        recorder.selected( f.target, 0 );
        recorder.finish( "exhausted", Statistics{} );
        recorder.selected( f.target, 0 );
        SYMSALA_CHECK( !recorder.error() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.bindings->materialized_count(),
            .expected = 0u
        } );
    } );
}

} // namespace sala::sym::test
