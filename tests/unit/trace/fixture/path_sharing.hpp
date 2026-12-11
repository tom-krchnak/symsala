#pragma once

#include "exec/fixture/path_sharing.hpp"
#include "fixture/directory.hpp"
#include "trace/recorder.hpp"


namespace sala::sym::test
{

struct PathTraceFixture : PathSharingFixture
{
    static Program make_program()
    {
        sala::Program program;
        program.set_num_cpu_bits( 64 );
        program.set_entry_function( 0 );
        program.push_back_function( "main" ).push_back_basic_block()
            .push_back_instruction().set_opcode( Opcode::RET );

        return Program( std::move( program ) );
    }

    PathTraceFixture() : PathSharingFixture( 4096 )
    {
        config.file = files.path / "path.jsonl";
        state.path_cond = path;
    }

    TemporaryDirectory files;
    Program program = make_program();
    trace::Config config;
    exec::State state{ 0, mem::State{} };
};

} // namespace sala::sym::test
