#pragma once

#include "exec/fixture/nondet_memory.hpp"
#include "exec/branch/enum_fold.hpp"
#include "exec/branch/bool_tail.hpp"
#include "exec/branch/pure_return.hpp"

#include <vector>

namespace sala::sym::test
{

struct PredicateFoldFixture : NondetMemoryFixture
{
    using NondetMemoryFixture::NondetMemoryFixture;

    enum class Kind
    {
        Normal,
        Uninitialized,
        InvalidRead,
        Effect,
        Division,
        Alias
    };

    struct Shape
    {
        u32 function;
        u32 root;
        u32 first_body;
        u32 main;
        u32 good;
    };

    u32 return_suffix()
    {
        const auto f = function( "return_suffix",
            { 1, 4, 4, 8, 1 }, { pointer_bytes() } );
        emit( f, 0, Opcode::EXTEND, "ll", { 1, 0 }, "s" );
        emit( f, 0, Opcode::COPY, "ll", { 2, 1 } );
        emit( f, 0, Opcode::EXTEND, "ll", { 3, 2 }, "u" );
        emit( f, 0, Opcode::TRUNCATE, "ll", { 4, 3 }, "u" );
        emit( f, 0, Opcode::STORE, "pl", { 0, 4 } );
        emit( f, 0, Opcode::RET );

        return f;
    }

    u32 local( u32 function, u64 bytes )
    {
        auto &f = program.function_ref( function );
        const auto id = static_cast< u32 >( f.local_variables().size() );
        f.push_back_local_variable().set_num_bytes( bytes );

        return id;
    }

    void successors( u32 function, u32 block, std::initializer_list< u32 > edges )
    {
        for ( auto edge : edges )
        {
            program.function_ref( function ).basic_block_ref( block )
                .push_back_successor( edge );
        }
    }

    // Caller slots: data[ 2 ], data pointer, result, result pointer, input A,
    // input B, expected result, comparison scratch.
    u32 caller( bool initialized = true )
    {
        const auto ptr = pointer_bytes();
        const auto main = function( "main", { 2, ptr, 1, ptr, 1, 1, 1, 1 } );
        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );

        const auto input = initialized
            ? memory_function()
            : external( "__VERIFIER_nondet_uchar", { ptr } );
        if ( initialized )
            emit( main, 0, Opcode::CALL, "flc", { input, 1, constant( 2, ptr ) } );
        else
            emit( main, 0, Opcode::CALL, "fl", { input, 1 } );

        emit( main, 0, Opcode::LOAD, "ll", { 4, 1 } );
        emit( main, 0, Opcode::ADDRESS, "ll", { 3, 2 } );

        return main;
    }

    u32 check_result( u32 main )
    {
        const auto good = block( main ), bad = block( main );
        emit( main, 0, Opcode::EQUAL, "lll", { 7, 2, 6 }, "u" );
        emit( main, 0, Opcode::BRANCH, "l", { 7 } );
        successors( main, 0, { bad, good } );
        emit( main, bad, Opcode::__INVALID__ );
        emit( main, good, Opcode::RET );

        return good;
    }

    void second_input( u32 main )
    {
        const auto p = local( main, pointer_bytes() );
        const auto one = constant( 1, pointer_bytes() );
        emit( main, 0, Opcode::MOVEPTR, "llcc", { p, 1, one, one } );
        emit( main, 0, Opcode::LOAD, "ll", { 5, p } );
    }

    u32 effect()
    {
        const auto sink = global( 1 );
        // Static storage is explicitly initialized, independently of allocation contents.
        program.function_ref( 0 ).basic_block_ref( 0 ).pop_back_instruction();
        emit( 0, 0, Opcode::COPY, "sc", { sink, constant( 0, 1 ) } );
        emit( 0, 0, Opcode::RET );

        const auto f = function( "side_effect" );
        emit( f, 0, Opcode::COPY, "sc", { sink, constant( 1, 1 ) } );
        emit( f, 0, Opcode::RET );

        return f;
    }

    Shape enumeration( Kind kind = Kind::Normal, u32 count = 3 )
    {
        const auto ptr = pointer_bytes();
        const auto main = caller();
        const auto f = function( "enumeration", {}, { ptr, ptr } );
        const auto address = local( f, ptr );
        std::vector< u32 > pointers, values, conditions, literals;

        for ( u32 n = 0; n < count; ++n )
        {
            pointers.push_back( local( f, ptr ) );
            values.push_back( local( f, 1 ) );
            conditions.push_back( local( f, 1 ) );
            literals.push_back( constant( 3 + n * 6, 1 ) );
        }

        const auto destination = local( f, 1 );
        std::vector< u32 > atoms{ 0 };

        for ( u32 n = 1; n < count; ++n )
            atoms.push_back( block( f ) );

        const auto yes = block( f ), last = block( f ), join = block( f );
        emit( f, 0, Opcode::ADDRESS, "lp", { address, 1 } );

        for ( u32 n = 0; n < count; ++n )
        {
            emit( f, atoms[ n ], Opcode::LOAD, "ll", { pointers[ n ], address } );

            if ( n && kind == Kind::InvalidRead )
            {
                emit( f, atoms[ n ], Opcode::COPY, "lc",
                    { pointers[ n ], constant( 0, ptr ) } );
            }

            if ( n && kind == Kind::Effect )
                emit( f, atoms[ n ], Opcode::CALL, "f", { effect() } );

            emit( f, atoms[ n ], Opcode::LOAD, "ll", { values[ n ], pointers[ n ] } );
            emit( f, atoms[ n ], Opcode::EQUAL, "llc",
                { conditions[ n ], values[ n ], literals[ n ] }, "u" );

            if ( n + 1 == count )
            {
                emit( f, atoms[ n ], Opcode::JUMP );
                successors( f, atoms[ n ], { last } );
            }
            else
            {
                emit( f, atoms[ n ], Opcode::BRANCH, "l", { conditions[ n ] } );
                successors( f, atoms[ n ], { atoms[ n + 1 ], yes } );
            }
        }

        emit( f, yes, Opcode::COPY, "lc", { destination, constant( 1, 1 ) } );
        emit( f, yes, Opcode::JUMP );
        successors( f, yes, { join } );
        emit( f, last, Opcode::COPY, "ll", { destination, conditions.back() } );
        emit( f, last, Opcode::JUMP );
        successors( f, last, { join } );
        emit( f, join, Opcode::STORE, "pl", { 0, destination } );
        emit( f, join, Opcode::RET );

        emit( main, 0, Opcode::CALL, "fll", { f, 3, 1 } );
        emit( main, 0, Opcode::EQUAL, "llc", { 6, 4, literals.front() }, "u" );

        for ( u32 n = 1; n < count; ++n )
        {
            emit( main, 0, Opcode::EQUAL, "llc", { 7, 4, literals[ n ] }, "u" );
            emit( main, 0, Opcode::OR, "lll", { 6, 6, 7 } );
        }

        return { f, 0, atoms[ 1 ], main, check_result( main ) };
    }

    Shape boolean_tail( Kind kind = Kind::Normal )
    {
        const auto ptr = pointer_bytes();
        const auto main = caller();

        second_input( main );
        const auto f = function( "boolean_tail",
            { 1, 1, 1, ptr, 1, 1 }, { ptr, 1, 1 } );
        const auto root = block( f );
        const auto no = block( f );
        const auto yes = block( f );
        const auto join = block( f );

        emit( f, 0, Opcode::COPY, "lp", { 0, 1 } );
        if ( kind != Kind::Uninitialized )
            emit( f, 0, Opcode::COPY, "lp", { 2, 2 } );

        emit( f, 0, Opcode::ADDRESS, "ll", { 3, 2 } );
        if ( kind == Kind::InvalidRead )
            emit( f, 0, Opcode::COPY, "lc", { 3, constant( 0, ptr ) } );

        emit( f, 0, Opcode::JUMP );
        successors( f, 0, { root } );
        emit( f, root, Opcode::BRANCH, "l", { 0 } );
        successors( f, root, { no, yes } );
        if ( kind == Kind::Effect )
            emit( f, no, Opcode::CALL, "f", { effect() } );

        emit( f, no, Opcode::LOAD, "ll", { 4, 3 } );
        emit( f, no, Opcode::UNEQUAL, "llc", { 1, 4, constant( 0, 1 ) }, "u" );
        emit( f, no, Opcode::JUMP );
        successors( f, no, { join } );
        emit( f, yes, Opcode::COPY, "lc", { 1, constant( 1, 1 ) } );
        emit( f, yes, Opcode::JUMP );
        successors( f, yes, { join } );
        emit( f, join, Opcode::STORE, "pl", { 0, 1 } );
        emit( f, join, Opcode::RET );
        emit( main, 0, Opcode::CALL, "flll", { f, 3, 4, 5 } );
        emit( main, 0, Opcode::UNEQUAL, "llc", { 6, 4, constant( 0, 1 ) }, "u" );
        emit( main, 0, Opcode::UNEQUAL, "llc", { 7, 5, constant( 0, 1 ) }, "u" );
        emit( main, 0, Opcode::OR, "lll", { 6, 6, 7 } );

        return { f, root, no, main, check_result( main ) };
    }

    Shape pure_return( Kind kind = Kind::Normal )
    {
        const auto ptr = pointer_bytes();
        const auto main = caller( kind != Kind::Uninitialized );
        const auto f = function( "pure_predicate", { ptr, ptr, 1, 1,
            ptr, 1, 4, 4, 4, 1, ptr, 1, 1, 1, 8, ptr, 8 }, { ptr, ptr } );
        const auto first = block( f );
        const auto second = block( f );
        const auto no = block( f );
        const auto yes = block( f );
        const auto join = block( f );

        emit( f, 0, Opcode::ADDRESS, "lp", { 0, 1 } );
        emit( f, 0, Opcode::LOAD, "ll", { 1, 0 } );
        emit( f, 0, Opcode::LOAD, "ll", { 2, 1 } );
        if ( kind == Kind::Alias )
        {
            // A partial byte load later aliases an omitted 8-byte private store.
            emit( f, 0, Opcode::EXTEND, "ll", { 16, 2 }, "u" );
            emit( f, 0, Opcode::OR, "llc", { 16, 16, constant( 0x300, 8 ) } );
            emit( f, 0, Opcode::ADDRESS, "ll", { 1, 14 } );
            emit( f, 0, Opcode::STORE, "ll", { 1, 16 } );
        }

        emit( f, 0, Opcode::EQUAL, "llc", { 3, 2, constant( 0, 1 ) }, "u" );
        emit( f, 0, Opcode::BRANCH, "l", { 3 } );
        successors( f, 0, { first, yes } );

        if ( kind == Kind::Effect )
            emit( f, first, Opcode::CALL, "f", { effect() } );

        if ( kind == Kind::Alias )
        {
            emit( f, first, Opcode::ADDRESS, "ll", { 15, 14 } );
            emit( f, first, Opcode::STORE, "lc", { 15, constant( 0, 8 ) } );
        }

        const auto one = constant( 1, ptr );
        emit( f, first, Opcode::MOVEPTR, "llcc", { 4, 1, one, one } );
        if ( kind == Kind::InvalidRead )
            emit( f, first, Opcode::COPY, "lc", { 4, constant( 0, ptr ) } );

        emit( f, first, Opcode::LOAD, "ll", { 5, 4 } );
        emit( f, first, Opcode::EXTEND, "ll", { 6, 5 }, "u" );
        emit( f, first, Opcode::AND, "llc", { 7, 6, constant( 3, 4 ) } );
        emit( f, first, kind == Kind::Division ? Opcode::DIV : Opcode::SHL,
            "llc", { 8, 7, constant( 1, 4 ) }, "u" );
        emit( f, first, Opcode::EQUAL, "llc", { 9, 8, constant( 6, 4 ) }, "u" );
        emit( f, first, Opcode::ADDRESS, "ll", { 10, 11 } );
        emit( f, first, Opcode::STORE, "ll", { 10, 9 } );
        emit( f, first, Opcode::LOAD, "ll", { 12, 10 } );
        emit( f, first, Opcode::BRANCH, "l", { 12 } );
        successors( f, first, { no, second } );
        emit( f, second, Opcode::EQUAL, "llc", { 9, 2, constant( 2, 1 ) }, "u" );
        emit( f, second, Opcode::BRANCH, "l", { 9 } );
        successors( f, second, { no, yes } );
        emit( f, no, Opcode::COPY, "lc", { 13, constant( 0, 1 ) } );
        emit( f, no, Opcode::JUMP );
        successors( f, no, { join } );
        emit( f, yes, Opcode::COPY, "lc", { 13, constant( 1, 1 ) } );
        emit( f, yes, Opcode::JUMP );
        successors( f, yes, { join } );
        emit( f, join, Opcode::STORE, "pl", { 0, 13 } );
        emit( f, join, Opcode::RET );
        emit( main, 0, Opcode::CALL, "fll", { f, 3, 1 } );
        emit( main, 0, Opcode::EQUAL, "llc", { 6, 4, constant( 0, 1 ) }, "u" );

        if ( kind == Kind::Normal || kind == Kind::Effect )
        {
            second_input( main );
            emit( main, 0, Opcode::AND, "llc", { 5, 5, constant( 3, 1 ) } );
            emit( main, 0, Opcode::EQUAL, "llc", { 5, 5, constant( 3, 1 ) }, "u" );
            emit( main, 0, Opcode::EQUAL, "llc", { 7, 4, constant( 2, 1 ) }, "u" );
            emit( main, 0, Opcode::AND, "lll", { 5, 5, 7 } );
            emit( main, 0, Opcode::OR, "lll", { 6, 6, 5 } );
        }

        return { f, 0, first, main, check_result( main ) };
    }

    ProgramLocation branch( const Shape &shape ) const
    {
        const auto &blocks = program.functions()[ shape.function ].basic_blocks();
        const u32 last_instr = blocks[ shape.root ].instructions().size() - 1;

        return { shape.function, shape.root, last_instr };
    }
};

} // namespace sala::sym::test
