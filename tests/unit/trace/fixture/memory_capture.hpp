#pragma once

#include "fixture/directory.hpp"
#include "fixture/memory_inspection.hpp"
#include "fixture/program_builder.hpp"
#include "trace/fixture/records.hpp"
#include "trace/recorder.hpp"
#include "mem/memory.hpp"


namespace sala::sym::test
{

struct TraceCaptureCase
{
    const char *name;
    std::vector< u64 > locals;
    std::vector< u64 > parameters;
    u32 bytes;
    u32 captured_locals;
    u32 captured_parameters;
};

struct TraceCaptureFixture : ProgramBuilder, MemoryInspection
{
    TraceCaptureFixture( u32 bits, const std::vector< u64 > &locals,
        const std::vector< u64 > &parameters )
        : ProgramBuilder( bits )
        , owner( smt::ProviderKind::Z3 )
        , ctx( owner.terms() )
        , memory( ctx, TargetLayout{ .ptr_bits = bits } )
        , target( 0, memory.initial() )
    {
        function_index = append_function( program, "capture", locals, parameters );
        emit( function_index, 0, Opcode::RET );
        bind( locals.size(), parameters.size() );
    }

    void enable( u64 limit = 10000, u32 memory_bytes = 0 )
    {
        config = {
            .file = files.path / "trace.jsonl",
            .max_events = limit,
            .memory_bytes = memory_bytes
        };
    }

    TraceRecords records() const { return trace_records( config.file ); }

    static u64 base( u64 index ) { return 1 + index * 1024; }

    void bind( u64 locals, u64 parameters )
    {
        bindings = make_ref< exec::FrameBindings >();
        bindings->reserve( parameters, locals );
        std::vector< u64 > bases;
        for ( u64 i = 0; i < locals + parameters; ++i )
            bases.push_back( base( i ) );
        for ( u64 i = 0; i < locals && i < 8; ++i )
            storage( target ).write( base( parameters + i ), u8( 0x40 + i ) );
        for ( u64 i = 0; i < parameters && i < 8; ++i )
            storage( target ).write( base( i ), u8( 0x80 + i ) );

        bindings->bind_concrete( std::move( bases ), parameters,
            ctx.bv_zero( memory.layout().ptr_bits ) );
        target.frames.clear();
        target.frames.push_back( exec::Frame{
            .loc = { function_index, 0, 0 },
            .scope = 1,
            .bindings = bindings
        } );
    }

    trace::Config config;
    TemporaryDirectory files;

    smt::Context owner;
    Expr::Context &ctx;
    mem::Memory memory;
    exec::State target;
    ref< exec::FrameBindings > bindings;
    u32 function_index;
};

} // namespace sala::sym::test
