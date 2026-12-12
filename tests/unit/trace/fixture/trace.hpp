#pragma once

#include "exec/fixture/nondet.hpp"
#include "exec/fixture/query_failure.hpp"
#include "trace/fixture/records.hpp"
#include "trace/recorder.hpp"

#include <boost/json.hpp>
#include <csignal>
#include <sys/resource.h>
#include <sys/stat.h>


namespace sala::sym::test
{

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
