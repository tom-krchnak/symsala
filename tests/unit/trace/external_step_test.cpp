#include "fixture/trace.hpp"
#include "exec/fixture/output.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( external_continuations_are_published_at_the_call_until_completion )
{
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS,
        search::Strategy::AStar, search::Strategy::ProgressAStar, search::Strategy::AStar2 };
    const std::array runs = { 0u, 1u };

    for_subtests( combinations( pointer_widths, strategies ),
        [ & ]( u32 bits, auto strategy )
    {
        OutputFixture f( bits );
        const auto call = f.prepare( "printf", "a" );
        f.emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );
        f.emit( call.main, 0, Opcode::RET );
        f.cover_error_call();
        f.external( "reach_error" );
        f.config.search.strategy = strategy;

        for_subtests( combinations( runs ), [ & ]( u32 run )
        {
            f.config.trace.file = f.files.path
                / ( "external-" + std::to_string( run ) + ".jsonl" );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.run(),
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();
            SYMSALA_CHECK( !f.state().external.has_value() );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state().depth,
                .expected = 8u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->statistics().eval.instructions,
                .expected = statistics_count( 8 ),
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->statistics().exec.max_pending_states,
                .expected = statistics_count( 1 ),
            } );

            const auto records = trace_records( f.config.trace.file );
            SYMSALA_CHECK_EQUAL( {
                .actual = trace_count( records, "enqueue" ),
                .expected = 8u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = trace_count( records, "select" ),
                .expected = 8u,
            } );
            u32 continuations = 0, advances = 0;
            for ( const auto &record : records )
            {
                if ( !trace_type( record, "enqueue" ) )
                    continue;

                const auto &frames = record.at( "frames" ).as_array();
                SYMSALA_CHECK( !frames.empty() );
                const auto &pc = frames.back().as_object().at( "pc" ).as_object();
                if ( record.contains( "external" ) )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = pc.at( "function" ).as_int64(),
                        .expected = call.main,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = pc.at( "instruction" ).as_int64(),
                        .expected = 3u,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = record.at( "external" ).as_object()
                            .at( "offset" ).as_string(),
                        .expected = std::to_string( continuations ),
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = record.at( "depth" ).as_string(),
                        .expected = std::to_string( 5 + continuations ),
                    } );

                    ++continuations;
                }
                else if ( pc.at( "function" ).as_int64() == call.main
                    && pc.at( "instruction" ).as_int64() == 4 )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = record.at( "depth" ).as_string(),
                        .expected = "7",
                    } );
                    ++advances;
                }
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = continuations,
                .expected = 2u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = advances,
                .expected = 1u,
            } );
        } );
    } );
}

SYMSALA_TEST( external_forks_publish_ordered_continuation_and_advance_outcomes )
{
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS,
        search::Strategy::AStar, search::Strategy::ProgressAStar, search::Strategy::AStar2 };
    const std::array runs = { 0u, 1u };

    for_subtests( combinations( pointer_widths, strategies ),
        [ & ]( u32 bits, auto strategy )
    {
        OutputFixture f( bits );
        const auto call = f.forked_byte( false, 0 );
        f.cover_error_call();
        f.external( "reach_error" );
        f.config.search.strategy = strategy;

        for_subtests( combinations( runs ), [ & ]( u32 run )
        {
            f.config.trace.file = f.files.path
                / ( "fork-" + std::to_string( run ) + ".jsonl" );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.run(),
                .expected = exec::RunResult::Exhausted,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->num_states(),
                .expected = 2u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->statistics().eval.instructions,
                .expected = statistics_count( 17 ),
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state( 0 ).depth,
                .expected = 16u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.state( 1 ).depth,
                .expected = 15u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_bits( f.state( 0 ), call.slot ),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_bits( f.state( 1 ), call.slot ),
                .expected = 0u,
            } );

            const auto records = trace_records( f.config.trace.file );
            SYMSALA_CHECK_EQUAL( {
                .actual = trace_count( records, "fork" ),
                .expected = 1u,
            } );
            u32 published = 0;
            for ( const auto &record : records )
            {
                if ( !trace_type( record, "enqueue" )
                        || record.at( "depth" ).as_string() != "14" )
                    continue;

                SYMSALA_CHECK_EQUAL( {
                    .actual = record.at( "state" ).as_string(),
                    .expected = std::to_string( published ),
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = record.contains( "external" ),
                    .expected = published == 0,
                } );

                const auto &pc = record.at( "frames" ).as_array().back()
                    .as_object().at( "pc" ).as_object();
                SYMSALA_CHECK_EQUAL( {
                    .actual = pc.at( "instruction" ).as_int64(),
                    .expected = 11 + published,
                } );

                ++published;
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = published,
                .expected = 2u,
            } );
        } );
    } );
}

} // namespace sala::sym::test
