#pragma once

#include "exec/fixture/branch_fold.hpp"
#include "exec/branch/fold_analysis.hpp"

namespace sala::sym::test
{

struct FoldDirectReadFixture : BranchFoldFixture
{
    using BranchFoldFixture::BranchFoldFixture;
    enum class Read
    {
        Direct,
        Offset,
        EscapingOffset,
        NegativeOffset,
        Overflow,
        DynamicOffset,
        Forged,
        InterveningCall,
        AddressTakenTemporary,
        WrongPointerWidth
    };

    Shape reader( Read kind )
    {
        const auto shape = extended_diamond( false );
        auto &function = program.function_ref( shape.main );
        const auto append = [ & ]( u32 bytes )
        {
            const auto id = static_cast< u32 >( function.local_variables().size() );
            function.push_back_local_variable().set_num_bytes( bytes );
            return id;
        };

        const auto object = append( 8 );
        const auto pointer = append( kind == Read::WrongPointerWidth ? 1 : pointer_bytes() );
        const auto loaded = append( kind == Read::AddressTakenTemporary ? 1 : 4 );
        const auto dynamic = append( pointer_bytes() );

        function.basic_block_ref( shape.join ).pop_back_instruction();
        emit( shape.main, shape.join, Opcode::COPY, "lc",
            { object, constant( 0x12345678, 8 ) } );
        emit( shape.main, shape.join, Opcode::COPY, "lc",
            { dynamic, constant( 1, pointer_bytes() ) } );

        const auto target = kind == Read::AddressTakenTemporary ? 8u : object;
        emit( shape.main, shape.join, Opcode::ADDRESS, "ll", { pointer, target } );

        if ( kind == Read::Forged )
        {
            emit( shape.main, shape.join, Opcode::I2P, "lc",
                { pointer, constant( 1, pointer_bytes() ) }, "u" );
        }
        else if ( kind == Read::InterveningCall )
        {
            const auto input = external( "__VERIFIER_nondet_uint", { pointer_bytes() } );
            emit( shape.main, shape.join, Opcode::CALL, "fl", { input, pointer } );
        }
        else if ( kind == Read::DynamicOffset )
        {
            emit( shape.main, shape.join, Opcode::MOVEPTR, "lllc",
                { pointer, pointer, dynamic, constant( 4, pointer_bytes() ) } );
        }
        else if ( kind != Read::Direct && kind != Read::AddressTakenTemporary
                && kind != Read::WrongPointerWidth )
        {
            const auto maximum = pointer_bytes() == 4 ? u64( 0xffffffffu ) : ~u64( 0 );
            const auto index = kind == Read::EscapingOffset ? 2u
                : kind == Read::NegativeOffset || kind == Read::Overflow ? maximum : 1u;
            const auto stride = kind == Read::Overflow ? 2u : 4u;
            emit( shape.main, shape.join, Opcode::MOVEPTR, "llcc",
                { pointer, pointer, constant( index, pointer_bytes() ),
                    constant( stride, pointer_bytes() ) } );
        }

        emit( shape.main, shape.join, Opcode::LOAD, "ll", { loaded, pointer } );
        emit( shape.main, shape.join, Opcode::BRANCH, "l", { 7 } );
        return shape;
    }

    bool recognized( const Shape &shape ) const
    {
        Program inspected( program );
        exec::BranchFoldAnalysis analysis( inspected );
        return analysis.find( { shape.main, 0, 0 } ).has_value();
    }
};

} // namespace sala::sym::test
