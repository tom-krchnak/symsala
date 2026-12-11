#include "fixture/external_call.hpp"
#include "fixture/trace.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( synchronous_external_effects_preserve_publication_and_terminal_cursors )
{
    const std::array strategies = { search::Strategy::DFS, search::Strategy::BFS,
        search::Strategy::AStar, search::Strategy::ProgressAStar, search::Strategy::AStar2 };
    const std::array names = { "calloc", "exit", "abort", "__assert_fail" };
    const std::array runs = { 0u, 1u };

    for_subtests( combinations( pointer_widths, strategies, names ),
        [ & ]( u32 bits, auto strategy, const char *name )
    {
        ExternalCallTraceFixture f( bits, name );
        f.config.search.strategy = strategy;
        const bool allocates = std::string_view( name ) == "calloc";
        const auto expected_status = allocates || std::string_view( name ) == "exit"
            ? exec::State::Status::Completed : exec::State::Status::Aborted;

        for_subtests( combinations( runs ),
            [ & ]( u32 run )
        {
            f.config.trace.file = f.files.path / ( std::to_string( run ) + ".jsonl" );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.run(),
                .expected = exec::RunResult::Exhausted,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->num_states(),
                .expected = allocates ? 2u : 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.executor->statistics().eval.instructions,
                .expected = statistics_count( allocates ? 7 : 3 ),
            } );

            for ( u64 i = 0; i < f.executor->num_states(); ++i )
            {
                const auto &state = f.state( i );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.status(),
                    .expected = expected_status,
                } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = state.depth,
                    .expected = allocates ? 5u : 3u,
                } );
                SYMSALA_CHECK( !state.external );

                if ( allocates )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.static_pointer( state, f.result_slot ) == 0,
                        .expected = i == 1,
                    } );
                }
            }

            const auto records = trace_records( f.config.trace.file );
            SYMSALA_CHECK_EQUAL( {
                .actual = trace_count( records, "fork" ),
                .expected = allocates ? 1u : 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = trace_count( records, "enqueue" ),
                .expected = allocates ? 7u : 3u,
            } );

            u32 published = 0, terminal = 0;
            for ( const auto &record : records )
            {
                if ( trace_type( record, "enqueue" )
                    && record.at( "depth" ).as_string() == "3" )
                {
                    SYMSALA_CHECK( allocates );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = record.at( "state" ).as_string(),
                        .expected = std::to_string( published ),
                    } );

                    const auto &pc = record.at( "frames" ).as_array().back()
                        .as_object().at( "pc" ).as_object();
                    SYMSALA_CHECK_EQUAL( {
                        .actual = pc.at( "function" ).as_int64(),
                        .expected = f.main,
                    } );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = pc.at( "instruction" ).as_int64(),
                        .expected = 2u,
                    } );
                    SYMSALA_CHECK( !record.contains( "external" ) );
                    ++published;
                }

                if ( !allocates && trace_type( record, "state_status" ) )
                {
                    const auto &pc = record.at( "frames" ).as_array().back()
                        .as_object().at( "pc" ).as_object();
                    SYMSALA_CHECK_EQUAL( {
                        .actual = pc.at( "instruction" ).as_int64(),
                        .expected = 1u,
                    } );

                    ++terminal;
                }
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = published,
                .expected = allocates ? 2u : 0u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = terminal,
                .expected = allocates ? 0u : 1u,
            } );
        } );
    } );
}

} // namespace sala::sym::test
