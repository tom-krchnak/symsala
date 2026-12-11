#pragma once

#include "exec/fixture/nondet.hpp"
#include "exec/fixture/query_failure.hpp"
#include "trace/recorder.hpp"

#include <boost/json.hpp>
#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>


namespace sala::sym::test
{

using TraceRecords = std::vector< boost::json::object >;

inline TraceRecords trace_records( const std::filesystem::path &path )
{
    std::ifstream input( path );
    SYMSALA_CHECK( input.good() );
    TraceRecords records;

    std::string line;
    while ( std::getline( input, line ) )
        records.push_back( boost::json::parse( line ).as_object() );

    SYMSALA_CHECK( !records.empty() );
    for ( u64 i = 0; i < records.size(); ++i )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = records[ i ].at( "seq" ).as_string(),
            .expected = std::to_string( i + 1 ),
        } );
    }

    return records;
}

inline bool trace_type( const boost::json::object &record, std::string_view type )
{
    const auto &text = record.at( "type" ).as_string();
    return std::string_view( text.data(), text.size() ) == type;
}

inline u64 trace_count( const TraceRecords &records, std::string_view type )
{
    return std::count_if( records.begin(), records.end(),
        [ & ]( const auto &record ) { return trace_type( record, type ); } );
}

struct TraceFixture : NondetFixture
{
    explicit TraceFixture( unsigned bits = 64, bool coverage = false )
        : NondetFixture( bits )
    {
        config.fold_branches = false;
        const auto main = function( "main", { 4, pointer_bytes() } );
        const auto input = external( "__VERIFIER_nondet_int", { pointer_bytes() } );
        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        emit( main, 0, Opcode::CALL, "fl", { input, 1 } );

        const auto good = equal_branch( main, 0, 0, constant( 7, 4 ) );
        if ( coverage )
        {
            cover_error_call();
            emit( main, good, Opcode::CALL, "f", { external( "reach_error" ) } );
        }

        emit( main, good, Opcode::RET );
    }

    void enable( u64 limit = 10000, u32 memory = 0 )
    {
        config.trace = {
            .file = files.path / "trace.jsonl",
            .max_events = limit,
            .memory_bytes = memory
        };
    }

    void fail_branches()
    {
        auto &main = program.function_ref( program.entry_function() );
        main.basic_block_ref( 1 ).instruction_ref( 0 ).set_opcode( Opcode::HALT );
        main.basic_block_ref( 2 ).instruction_ref( 0 ).set_opcode( Opcode::__INVALID__ );
    }

    exec::Executor plain_executor()
    {
        return exec::Executor( Program( program ), config );
    }

    TraceRecords records() const { return trace_records( config.trace.file ); }
};

// A real regular-file write failure, confined to this serial test's scope.
// Restoration also happens if an assertion throws; no foreign FD is closed.
struct BlockFileWrites
{
    BlockFileWrites()
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = ::getrlimit( RLIMIT_FSIZE, &previous ),
            .expected = 0,
        } );
        handler = std::signal( SIGXFSZ, SIG_IGN );
        SYMSALA_CHECK( handler != SIG_ERR );
        auto blocked = previous;
        blocked.rlim_cur = 0;
        if ( ::setrlimit( RLIMIT_FSIZE, &blocked ) != 0 )
        {
            std::signal( SIGXFSZ, handler );
            throw ERROR( "cannot inject trace write failure" );
        }
    }

    ~BlockFileWrites()
    {
        ::setrlimit( RLIMIT_FSIZE, &previous );
        std::signal( SIGXFSZ, handler );
    }

    BlockFileWrites( const BlockFileWrites & ) = delete;
    BlockFileWrites &operator=( const BlockFileWrites & ) = delete;

    rlimit previous{};
    using Handler = void ( * )( int );
    Handler handler = SIG_DFL;
};

} // namespace sala::sym::test
