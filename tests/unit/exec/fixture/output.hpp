#pragma once

#include "exec/fixture/strings.hpp"


namespace sala::sym::test
{

struct OutputFixture : StringsFixture
{
    using StringsFixture::StringsFixture;

    struct Call
    {
        u32 main;
        u32 callee;
        u32 slot;
    };

    Call prepare( const std::string &name, std::string_view format )
    {
        const auto ptr = pointer_bytes();
        const auto main = function( "main", { ptr, ptr, ptr, 4, 1 } );
        const auto callee = external( name, { ptr, ptr } );
        const auto slot = global( 4 );
        const auto marker = constant( 0x12345678, 4 );
        const auto source = text( format );
        emit( main, 0, Opcode::COPY, "sc", { slot, marker } );
        emit( main, 0, Opcode::ADDRESS, "ls", { 0, slot } );
        emit( main, 0, Opcode::ADDRESS, "lc", { 1, source } );
        return { main, callee, slot };
    }

    void unused_arguments( Instr &call, u32 count )
    {
        const auto value = constant( 1234567, 4 );
        for ( u32 i = 0; i < count; ++i )
            call.push_back_operand( value, Descriptor::CONSTANT );
    }

    Call forked_byte( bool string, u32 unused )
    {
        const auto call = prepare( "printf", string ? "[%s]%d" : "" );
        const auto buffer = global( 2 );
        const auto zero = constant( 0, 2 );
        const auto one = constant( 1, 1 );
        const auto letter = constant( 'a', 1 );
        const auto input = external( "__VERIFIER_nondet_uchar", { pointer_bytes() } );

        emit( call.main, 0, Opcode::COPY, "sc", { buffer, zero } );
        emit( call.main, 0, Opcode::ADDRESS, "ll", { 2, 4 } );
        emit( call.main, 0, Opcode::CALL, "fl", { input, 2 } );
        emit( call.main, 0, Opcode::AND, "llc", { 4, 4, one } );
        emit( call.main, 0, Opcode::MUL, "llc", { 4, 4, letter } );
        emit( call.main, 0, Opcode::ADDRESS, "ls", { 2, buffer } );
        emit( call.main, 0, Opcode::STORE, "ll", { 2, 4 } );

        Instr *instruction;
        if ( string )
        {
            const auto seven = constant( 7, 4 );
            instruction = &emit( call.main, 0, Opcode::CALL, "flllc",
                { call.callee, 0, 1, 2, seven } );
        }
        else
        {
            emit( call.main, 0, Opcode::COPY, "ll", { 1, 2 } );
            instruction = &emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );
        }

        unused_arguments( *instruction, unused );
        emit( call.main, 0, Opcode::RET );
        return call;
    }

    Call forked_destination( bool string, u32 unused )
    {
        const auto call = prepare( "printf", string ? "%s" : "abc" );
        const auto one = constant( 1, pointer_bytes() );
        const auto input = external( "__VERIFIER_nondet_size_t", { pointer_bytes() } );
        emit( call.main, 0, Opcode::ADDRESS, "ll", { 1, 2 } );
        emit( call.main, 0, Opcode::CALL, "fl", { input, 1 } );
        emit( call.main, 0, Opcode::AND, "llc", { 2, 2, one } );
        emit( call.main, 0, Opcode::MUL, "lll", { 0, 0, 2 } );
        const auto format = text( string ? "%s" : "abc" );
        emit( call.main, 0, Opcode::ADDRESS, "lc", { 1, format } );

        Instr *instruction;
        if ( string )
        {
            const auto source = text( "abc" );
            emit( call.main, 0, Opcode::ADDRESS, "lc", { 2, source } );
            instruction = &emit( call.main, 0, Opcode::CALL, "flll",
                { call.callee, 0, 1, 2 } );
        }
        else
            instruction = &emit( call.main, 0, Opcode::CALL, "fll", { call.callee, 0, 1 } );

        unused_arguments( *instruction, unused );
        const auto done = expect_equal( call.main, 0,
            { call.slot, Descriptor::STATIC }, 3, 4 );
        emit( call.main, done, Opcode::RET );

        return call;
    }

    void target_after_input( u32 main, u32 block )
    {
        const auto input = external( "__VERIFIER_nondet_uint", { pointer_bytes() } );
        const auto target = external( "reach_error" );
        const auto value = constant( 17, 4 );
        emit( main, block, Opcode::ADDRESS, "ll", { 2, 3 } );
        emit( main, block, Opcode::CALL, "fl", { input, 2 } );
        const auto good = equal_branch( main, block, 3, value );
        emit( main, good, Opcode::CALL, "f", { target } );
    }
};

} // namespace sala::sym::test
