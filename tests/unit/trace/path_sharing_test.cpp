#include "fixture/path_sharing.hpp"
#include "fixture/trace.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( path_trace_snapshots_capture_recent_constraints_without_flattening_prefixes )
{
    PathTraceFixture f;

    trace::Recorder recorder( f.config, f.program, "dfs" );
    const auto before = f.faults.retains;
    recorder.selected( f.state, 0 );
    const auto retains = f.faults.retains - before;
    recorder.finish( "exhausted", f._stats );

    SYMSALA_CHECK( recorder.error() == nullptr );
    SYMSALA_CHECK( retains <= 64 );

    const auto records = trace_records( f.config.file );
    SYMSALA_CHECK_EQUAL( {
        .actual = records.size(),
        .expected = 3u,
    } );
    const auto &snapshot = records[ 1 ];
    SYMSALA_CHECK( trace_type( snapshot, "select" ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = snapshot.at( "constraint_count" ).as_string(),
        .expected = "4096",
    } );
    const auto &constraints = snapshot.at( "constraints" ).as_array();
    SYMSALA_CHECK_EQUAL( {
        .actual = constraints.size(),
        .expected = 8u,
    } );
    for ( u64 i = 0; i < constraints.size(); ++i )
    {
        const auto &expected = f.symbols[ f.symbols.size() - constraints.size() + i ];
        SYMSALA_CHECK_EQUAL( {
            .actual = constraints[ i ].as_object().at( "hash" ).as_string(),
            .expected = std::to_string( expected.identity_hash() ),
        } );
    }
}

} // namespace sala::sym::test
