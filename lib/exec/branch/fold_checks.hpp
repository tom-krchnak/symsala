#pragma once

#include "core/program.hpp"

#include <algorithm>
#include <initializer_list>


namespace sala::sym::exec::fold
{

inline u32 value_arity( Opcode opcode )
{
    switch ( opcode )
    {
        case Opcode::COPY:
        case Opcode::EXTEND:
        case Opcode::TRUNCATE:
        case Opcode::P2I:
        case Opcode::I2P:
            return 2;
        case Opcode::AND:
        case Opcode::OR:
        case Opcode::XOR:
        case Opcode::SHL:
        case Opcode::SHR:
            return 3;
        default:
            return 0;
    }
}

inline bool has_arity( const Instr &instr, u64 count )
{
    ASSERT( instr.operands().size() == instr.descriptors().size(),
        "operand and descriptor counts must match" );

    return instr.operands().size() == count;
}

inline bool has_descriptors( const Instr &instr,
    std::initializer_list< Descriptor > descriptors )
{
    return has_arity( instr, descriptors.size() )
        && std::equal( descriptors.begin(), descriptors.end(),
            instr.descriptors().begin() );
}

inline bool matches( const Instr &instr, Opcode opcode, Modifier modifier,
    std::initializer_list< Descriptor > descriptors )
{
    return instr.opcode() == opcode && instr.modifier() == modifier
        && has_descriptors( instr, descriptors );
}

inline bool integer_modifier( Modifier modifier )
{
    return modifier == Modifier::SIGNED || modifier == Modifier::UNSIGNED;
}

bool valid_resize( Opcode, Modifier, u64 destination_bytes, u64 source_bytes );

struct Checks
{
    Checks( const Program &program, u32 function )
        : _program( program )
        , _function( function )
    {}

    bool scalar_local( u32 local ) const;
    bool scalar_operand( const Instr &, u32 operand ) const;

    opt< u32 > addressed_local( u32 pointer, u64 max_bytes = 8 ) const;

    opt< u32 > returned_byte( const sala::BasicBlock & ) const;

    bool terminator( const sala::BasicBlock & ) const;

private:

    const Program &_program;
    u32 _function;
};

} // namespace sala::sym::exec::fold
