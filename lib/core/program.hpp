#pragma once

#include "core/error.hpp"
#include "core/types.hpp"


namespace sala::sym
{

struct ProgramLocation
{
    u32 func;
    u32 block;
    u32 instr;
};

struct ProgramView
{
    explicit ProgramView( const sala::Program &program )
        : _program( program )
    {}

    ProgramView( const sala::Program && ) = delete;

    u32 entry_index() const
    {
        return _program.entry_function();
    }

    bool has_initializer() const
    {
        const auto id = sala::Program::static_initializer();
        const auto &name = sala::Program::static_initializer_name();

        return entry_index() != id && id < _program.functions().size()
            && _program.functions()[ id ].name() == name;
    }

    bool is_initializer( u32 id ) const
    {
        return has_initializer() && id == sala::Program::static_initializer();
    }

    u32 initial_index() const
    {
        return has_initializer()
            ? sala::Program::static_initializer()
            : entry_index();
    }

    const sala::Function &entry() const
    {
        return function( entry_index() );
    }

    const sala::Function &initializer() const
    {
        ASSERT( has_initializer(), "program has no static initializer" );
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

    const sala::Program &_program;
};

} // namespace sala::sym
