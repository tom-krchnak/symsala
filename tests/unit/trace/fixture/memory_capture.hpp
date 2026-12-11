#pragma once

#include "trace/fixture/trace.hpp"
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

struct TraceCaptureFixture : TraceFixture
{
    TraceCaptureFixture( u32 bits, const std::vector< u64 > &locals,
        const std::vector< u64 > &parameters )
        : TraceFixture( bits )
        , owner( smt::ProviderKind::Z3 )
        , ctx( owner.terms() )
        , memory( ctx, TargetLayout{ .ptr_bits = bits } )
        , target( 0, memory.initial() )
    {
        function_index = function( "capture" );
        auto &definition = program.function_ref( function_index );
        for ( const auto size : locals )
            definition.push_back_local_variable().set_num_bytes( size );
        for ( const auto size : parameters )
            definition.push_back_parameter().set_num_bytes( size );

        emit( function_index, 0, Opcode::RET );
        bind( locals.size(), parameters.size() );
    }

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
            ctx.bv_zero( config.layout.ptr_bits ) );
        target.frames.clear();
        target.frames.push_back( exec::Frame{
            .loc = { function_index, 0, 0 },
            .scope = 1,
            .bindings = bindings
        } );
    }

    smt::Context owner;
    Expr::Context &ctx;
    mem::Memory memory;
    exec::State target;
    ref< exec::FrameBindings > bindings;
    u32 function_index;
};

} // namespace sala::sym::test
