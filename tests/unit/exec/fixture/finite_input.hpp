#pragma once

#include "exec/fixture/nondet.hpp"
#include "search/finite/probe.hpp"

namespace sala::sym::test
{

// A fresh sparse-alphabet scalar machine. The only memory of the preceding
// command is in main's frame. Step updates it indirectly through an argument.
struct FiniteInputFixture : NondetFixture
{
    u32 main, step, loop, update, compare, matched, never;
    static constexpr u32 first = 0xff01, second = 7;

    explicit FiniteInputFixture( u32 bits = 32 ) : NondetFixture( bits )
    {
        cover_error_call( "observe" );
        const auto ptr = pointer_bytes();
        main = function( "main", { 2, ptr, 1, 2, ptr, 2 } );
        const auto input = external( "__VERIFIER_nondet_ushort", { ptr } );
        const auto target = external( "observe" );
        step = function( "advance", { 1, 2 }, { ptr, 2, 2 } );
        const auto zero = constant( 0, 2 );
        const auto a = constant( first, 2 );
        const auto b = constant( second, 2 );
        never = constant( 9, 2 );
        loop = block( main );
        const auto check2 = block( main ), stop = block( main ), live = block( main );
        emit( main, 0, Opcode::COPY, "lc", { 3, zero } );
        emit( main, 0, Opcode::ADDRESS, "ll", { 4, 3 } );
        jump( main, 0, loop );
        emit( main, loop, Opcode::ADDRESS, "ll", { 1, 0 } );
        emit( main, loop, Opcode::CALL, "fl", { input, 1 } );
        emit( main, loop, Opcode::COPY, "ll", { 5, 0 } );
        emit( main, loop, Opcode::UNEQUAL, "llc", { 2, 0, a }, "u" );
        branch( main, loop, live, check2, 2 );
        emit( main, check2, Opcode::EQUAL, "llc", { 2, 0, b }, "u" );
        branch( main, check2, stop, live, 2 );
        emit( main, stop, Opcode::RET );
        emit( main, live, Opcode::CALL, "flll", { step, 4, 3, 0 } );
        jump( main, live, loop );

        update = block( step );
        compare = block( step );
        matched = block( step );
        emit( step, 0, Opcode::EQUAL, "lpc", { 0, 1, a }, "u" );
        branch( step, 0, update, compare, 0 );
        emit( step, compare, Opcode::EQUAL, "lpc", { 0, 2, b }, "u" );
        branch( step, compare, update, matched, 0 );
        emit( step, matched, Opcode::CALL, "f", { target } );
        emit( step, matched, Opcode::RET );
        emit( step, update, Opcode::STORE, "pp", { 0, 2 } );
        emit( step, update, Opcode::RET );
    }

    void jump( u32 f, u32 from, u32 to )
    {
        emit( f, from, Opcode::JUMP );
        program.function_ref( f ).basic_block_ref( from ).push_back_successor( to );
    }

    void branch( u32 f, u32 from, u32 no, u32 yes, u32 condition )
    {
        emit( f, from, Opcode::BRANCH, "l", { condition } );
        auto &bb = program.function_ref( f ).basic_block_ref( from );
        bb.push_back_successor( no );
        bb.push_back_successor( yes );
    }

    void replace( u32 f, u32 bb, u32 index, Opcode op, const std::string &descs,
                  std::initializer_list< u32 > args, const std::string &mod = {} )
    {
        const auto replacement = emit( f, bb, op, descs, args, mod );
        auto &block = program.function_ref( f ).basic_block_ref( bb );
        block.pop_back_instruction();
        block.instruction_ref( index ).assign( replacement );
    }

    void reach_on_input( u32 depth )
    {
        replace( step, 0, 0, Opcode::EQUAL, "lpc",
            { 0, 1, constant( depth - 1, 2 ) }, "u" );
        replace( step, update, 0, Opcode::ADD, "lpc",
            { 1, 1, constant( 1, 2 ) }, "u" );
        replace( step, update, 1, Opcode::STORE, "pl", { 0, 1 } );
        emit( step, update, Opcode::RET );
    }

    finite::ProbeResult probe() const
    {
        return finite::probe( Program( program ), "observe" );
    }
};

} // namespace sala::sym::test
