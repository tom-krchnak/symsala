#pragma once

#include "exec/fixture/external.hpp"
#include "search/finite/probe.hpp"


namespace sala::sym::test
{

struct FiniteSymbolFixture : ExternalFixture
{
    struct Input
    {
        const char *name;
        InputType type;
    };

    FiniteSymbolFixture( u32 bits, const Input &input )
        : ExternalFixture( bits )
    {
        cover_error_call( "observe" );
        const auto bytes = input_info( input.type, bits ).width / 8;
        const auto main = function( "main", { bytes, pointer_bytes(), 1 } );
        input_function = external( input.name, { pointer_bytes() } );
        const auto target = external( "observe" );
        const auto check = block( main );
        const auto stop = block( main );
        const auto hit = block( main );
        const auto zero = literal( 0, bytes );
        const auto one = literal( 1, bytes );

        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        emit( main, 0, Opcode::CALL, "fl", { input_function, 1 } );
        emit( main, 0, Opcode::EQUAL, "llc", { 2, 0, zero }, "u" );
        branch( main, 0, check, hit );
        emit( main, check, Opcode::EQUAL, "llc", { 2, 0, one }, "u" );
        branch( main, check, stop, hit );
        emit( main, stop, Opcode::RET );
        emit( main, hit, Opcode::CALL, "f", { target } );
        emit( main, hit, Opcode::RET );
    }

    u32 literal( u8 value, u32 bytes )
    {
        const auto index = static_cast< u32 >( program.constants().size() );
        auto &constant = program.push_back_constant();
        for ( u32 i = 0; i < bytes; ++i )
            constant.push_back_byte( i == 0 ? value : 0 );

        return index;
    }

    void branch( u32 function, u32 block, u32 no, u32 yes )
    {
        emit( function, block, Opcode::BRANCH, "l", { 2 } );
        auto &source = program.function_ref( function ).basic_block_ref( block );
        source.push_back_successor( no );
        source.push_back_successor( yes );
    }

    finite::ProbeResult probe() const
    {
        return finite::probe( Program( program ), "observe" );
    }

    u32 input_function;
};

} // namespace sala::sym::test
