#pragma once

#include "exec/fixture/floating_conversion.hpp"


namespace sala::sym::test
{

struct BranchFoldFixture : FloatingConversionFixture
{
    explicit BranchFoldFixture( unsigned bits = 64 )
        : FloatingConversionFixture( bits )
    {
        config.fold_branches = true;
    }

    struct Shape
    {
        u32 main;
        u32 left;
        u32 right;
        u32 join;
        u32 output;
    };

    Shape extended_diamond( bool edge_copies )
    {
        const auto shape = diamond( Opcode::EXTEND, Modifier::UNSIGNED,
            1, 4, true, 17, 29, 17, 29 );
        for ( u32 side = 0; side < 2; ++side )
        {
            auto &function = program.function_ref( shape.main );
            const auto byte = static_cast< u32 >( function.local_variables().size() );
            function.push_back_local_variable().set_num_bytes( 1 );
            const auto word = static_cast< u32 >( function.local_variables().size() );
            function.push_back_local_variable().set_num_bytes( 4 );
            const auto arm = side == 0 ? shape.left : shape.right;
            function.basic_block_ref( arm ).pop_back_instruction();
            function.basic_block_ref( arm ).pop_back_instruction();

            emit( shape.main, arm, Opcode::COPY, "ll", { byte, side + 2 } );
            emit( shape.main, arm, Opcode::EXTEND, "ll", { word, byte }, "u" );
            const auto edge = edge_copies ? block( shape.main ) : arm;
            if ( edge_copies )
            {
                emit( shape.main, arm, Opcode::JUMP );
                program.function_ref( shape.main ).basic_block_ref( arm ).successor_ref( 0 ) = edge;
                program.function_ref( shape.main ).basic_block_ref( edge ).push_back_successor( shape.join );
            }
            emit( shape.main, edge, Opcode::COPY, "ll", { 4, word } );
            emit( shape.main, edge, Opcode::JUMP );
        }
        return shape;
    }

    Shape diamond( Opcode opcode = Opcode::COPY, Modifier modifier = Modifier::NONE,
        u32 source_bytes = 4, u32 target_bytes = 4, bool initialize = true,
        u64 left_value = 0x12345678, u64 right_value = 0x76543210,
        u64 left_expected = 0x12345678, u64 right_expected = 0x76543210 )
    {
        const auto ptr = pointer_bytes();
        const auto main = function( "main", { 1, ptr, source_bytes,
            source_bytes, target_bytes, target_bytes, target_bytes, 1 } );
        const auto input = external( "__VERIFIER_nondet_bool", { ptr } );

        const auto left = block( main );
        const auto right = block( main );
        const auto join = block( main );
        const auto good = block( main );
        const auto bad = block( main );

        const auto output = global( target_bytes );
        const auto a = constant( left_value, source_bytes );
        const auto b = constant( right_value, source_bytes );
        const auto marker = constant( 0x5a, target_bytes );
        const auto expected_left = constant( left_expected, target_bytes );
        const auto expected_right = constant( right_expected, target_bytes );
        const auto mask = constant( 3, source_bytes );

        emit( main, 0, Opcode::COPY, "sc", { output, marker } );
        emit( main, 0, Opcode::COPY, "lc", { 4, marker } );
        if ( initialize )
            emit( main, 0, Opcode::COPY, "lc", { 2, a } );
        emit( main, 0, Opcode::COPY, "lc", { 3, b } );
        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        emit( main, 0, Opcode::BRANCH, "l", { 0 } );

        program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( left );
        program.function_ref( main ).basic_block_ref( 0 ).push_back_successor( right );

        const auto mod = modifier == Modifier::NONE
            ? std::string{} : sala::instruction_modifier_to_string( modifier );
        const bool binary = opcode == Opcode::AND || opcode == Opcode::OR
            || opcode == Opcode::XOR || opcode == Opcode::SHL || opcode == Opcode::SHR
            || opcode == Opcode::ADD;
        if ( binary )
        {
            emit( main, left, opcode, "llc", { 4, 2, mask }, mod );
            emit( main, right, opcode, "llc", { 4, 3, mask }, mod );
        }
        else
        {
            emit( main, left, opcode, "ll", { 4, 2 }, mod );
            emit( main, right, opcode, "ll", { 4, 3 }, mod );
        }

        emit( main, left, Opcode::JUMP );
        emit( main, right, Opcode::JUMP );

        program.function_ref( main ).basic_block_ref( left ).push_back_successor( join );
        program.function_ref( main ).basic_block_ref( right ).push_back_successor( join );

        emit( main, join, Opcode::COPY, "sl", { output, 4 } );

        if ( target_bytes == 1 )
            emit( main, join, Opcode::COPY, "ll", { 6, 0 } );
        else
            emit( main, join, Opcode::EXTEND, "ll", { 6, 0 }, "u" );

        emit( main, join, Opcode::SUB, "lcc", { 5, expected_right, expected_left }, "u" );
        emit( main, join, Opcode::MUL, "lll", { 5, 5, 6 }, "u" );
        emit( main, join, Opcode::ADD, "llc", { 5, 5, expected_left }, "u" );
        emit( main, join, Opcode::EQUAL, "lll", { 7, 4, 5 }, "u" );
        emit( main, join, Opcode::BRANCH, "l", { 7 } );

        program.function_ref( main ).basic_block_ref( join ).push_back_successor( bad );
        program.function_ref( main ).basic_block_ref( join ).push_back_successor( good );

        emit( main, bad, Opcode::__INVALID__ );
        emit( main, good, Opcode::RET );

        return { main, left, right, join, output };
    }
};

} // namespace sala::sym::test
