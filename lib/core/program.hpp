#pragma once

#include "core/error.hpp"
#include "core/types.hpp"
#include "sala/program.hpp"

#include <utility>


namespace sala::sym
{

using Instr      = sala::Instruction;

using Descriptor = Instr::Descriptor;
using Modifier   = Instr::Modifier;
using Opcode     = Instr::Opcode;


struct ProgramLocation
{
    u32 func;
    u32 block;
    u32 instr;
};


struct Program
{
    explicit Program( sala::Program program )
        : _program( std::move( program ) )
    {}

    unsigned num_cpu_bits() const
    {
        return _program.num_cpu_bits();
    }

    u32 entry_index() const
    {
        return _program.entry_function();
    }

    bool is_initializer( u32 id ) const
    {
        return id == sala::Program::static_initializer();
    }

    u32 initial_index() const
    {
        return sala::Program::static_initializer();
    }

    const sala::Function &entry() const
    {
        return function( entry_index() );
    }

    const sala::Function &initializer() const
    {
        return function( sala::Program::static_initializer() );
    }

    const sala::Function &function( u32 id ) const
    {
        ASSERT( id < _program.functions().size(), "function id is out of bounds" );
        return _program.functions()[ id ];
    }

    const sala::BasicBlock &block( u32 function_id, u32 id ) const
    {
        const auto &blocks = function( function_id ).basic_blocks();
        ASSERT( id < blocks.size(), "block id is out of bounds" );

        return blocks[ id ];
    }

    const sala::BasicBlock &block( ProgramLocation loc ) const
    {
        return block( loc.func, loc.block );
    }

    const Instr &instr( u32 function_id, u32 block_id, u32 id ) const
    {
        const auto &instructions = block( function_id, block_id ).instructions();
        ASSERT( id < instructions.size(), "instruction id is out of bounds" );

        return instructions[ id ];
    }

    const Instr &instr( ProgramLocation loc ) const
    {
        return instr( loc.func, loc.block, loc.instr );
    }

    const auto &functions() const
    {
        return _program.functions();
    }

    const auto &constants() const
    {
        return _program.constants();
    }

    const auto &statics() const
    {
        return _program.static_variables();
    }

    const auto &locals( u32 function_id ) const
    {
        return function( function_id ).local_variables();
    }

    const auto &params( u32 function_id ) const
    {
        return function( function_id ).parameters();
    }

    u64 operand_size( u32 function_id, const Instr &instr, u64 operand ) const
    {
        const auto id = instr.operands().at( operand );
        switch ( instr.descriptors().at( operand ) )
        {
            case Descriptor::LOCAL:
                return locals( function_id ).at( id ).num_bytes();
            case Descriptor::PARAMETER:
                return params( function_id ).at( id ).num_bytes();
            case Descriptor::STATIC:
                return statics().at( id ).num_bytes();
            case Descriptor::CONSTANT:
                return constants().at( id ).num_bytes();
            case Descriptor::FUNCTION:
                throw UNSUPPORTED( "function operand has no byte size" );
        }

        UNREACHABLE();
    }

private:

    sala::Program _program;
};

} // namespace sala::sym
