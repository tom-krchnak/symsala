#pragma once

#include "framework.hpp"
#include "core/program.hpp"

#include <initializer_list>
#include <string>
#include <string_view>


namespace sala::sym::test
{

struct ProgramOperand
{
    u32 index;
    Descriptor descriptor;
};

namespace program_builder_detail
{

inline void initialize_function( sala::Function &function,
    view< u64 > locals, view< u64 > parameters )
{
    function.push_back_basic_block();

    for ( const auto bytes : locals )
        function.push_back_local_variable().set_num_bytes( bytes );
    for ( const auto bytes : parameters )
        function.push_back_parameter().set_num_bytes( bytes );
}

} // namespace program_builder_detail

inline u32 append_function( sala::Program &program, const std::string &name,
    view< u64 > locals = {}, view< u64 > parameters = {} )
{
    const auto index = static_cast< u32 >( program.functions().size() );
    auto &function = program.push_back_function( name );
    program_builder_detail::initialize_function( function, locals, parameters );
    return index;
}

inline u32 append_block( sala::Program &program, u32 function )
{
    auto &definition = program.function_ref( function );
    const auto index = static_cast< u32 >( definition.basic_blocks().size() );
    definition.push_back_basic_block();
    return index;
}

inline Instr &append_instruction( sala::Program &program, u32 function, u32 block,
    Opcode opcode, std::initializer_list< ProgramOperand > operands = {},
    Modifier modifier = Modifier::NONE )
{
    auto &instr = program.function_ref( function ).basic_block_ref( block )
        .push_back_instruction();
    instr.set_opcode( opcode );
    instr.set_modifier( modifier );
    for ( const auto operand : operands )
        instr.push_back_operand( operand.index, operand.descriptor );

    return instr;
}

inline void add_successors( sala::Program &program, u32 function, u32 block,
    std::initializer_list< u32 > targets )
{
    auto &source = program.function_ref( function ).basic_block_ref( block );
    for ( const auto target : targets )
        source.push_back_successor( target );
}

// Program construction only: no executor, solver, memory, or run lifecycle.
struct ProgramBuilder
{
    using Operand = ProgramOperand;

    explicit ProgramBuilder( unsigned bits = 64 )
    {
        program.set_num_cpu_bits( bits );
        program.set_entry_function( 1 );
        const auto init = append_function( program, sala::Program::static_initializer_name() );
        append_instruction( program, init, 0, Opcode::RET );
    }

    // SALA definitions retain back-pointers to this program.
    ProgramBuilder( const ProgramBuilder & ) = delete;
    ProgramBuilder &operator=( const ProgramBuilder & ) = delete;
    ProgramBuilder( ProgramBuilder && ) = delete;
    ProgramBuilder &operator=( ProgramBuilder && ) = delete;

    u32 function( const std::string &name = "main",
        std::initializer_list< u64 > locals = {}, std::initializer_list< u64 > params = {} )
    {
        u32 index;
        if ( name == sala::Program::static_initializer_name() )
        {
            index = 0;
            auto &function = program.function_ref( index );
            function = sala::Function{};
            function.set_program( &program );
            function.set_index( index );
            function.set_name( name );
            program_builder_detail::initialize_function( function, locals, params );
        }
        else
            index = append_function( program, name, locals, params );

        if ( name == "main" )
            program.set_entry_function( index );

        return index;
    }

    u32 block( u32 function )
    {
        return append_block( program, function );
    }

    u32 constant( u64 value, u32 bytes )
    {
        SYMSALA_CHECK( bytes <= sizeof( value ) );
        const auto index = static_cast< u32 >( program.constants().size() );
        auto &constant = program.push_back_constant();
        for ( u32 i = 0; i < bytes; ++i )
            constant.push_back_byte( static_cast< u8 >( value >> ( 8 * i ) ) );
        return index;
    }

    u32 global( u64 bytes )
    {
        const auto index = static_cast< u32 >( program.static_variables().size() );
        program.push_back_static_variable().set_num_bytes( bytes );
        return index;
    }

    Instr &emit( u32 function, u32 block, Opcode opcode,
        std::string_view descriptors = {}, std::initializer_list< u32 > operands = {},
        std::string_view modifier = {} )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = descriptors.size(),
            .expected = operands.size(),
        } );

        Modifier mod = Modifier::NONE;
        if ( modifier == "s" )
            mod = Modifier::SIGNED;
        else if ( modifier == "u" )
            mod = Modifier::UNSIGNED;
        else if ( modifier == "f" )
            mod = Modifier::FLOATING;
        else if ( modifier == "w" )
            mod = Modifier::FLOATING_UNORDERED;
        else if ( !modifier.empty() )
            throw ERROR( "invalid test instruction modifier" );

        auto &instr = append_instruction( program, function, block, opcode, {}, mod );

        u32 i = 0;
        for ( const auto operand : operands )
        {
            Descriptor descriptor;
            switch ( descriptors[ i++ ] )
            {
                case 's': descriptor = Descriptor::STATIC;    break;
                case 'l': descriptor = Descriptor::LOCAL;     break;
                case 'p': descriptor = Descriptor::PARAMETER; break;
                case 'c': descriptor = Descriptor::CONSTANT;  break;
                case 'f': descriptor = Descriptor::FUNCTION;  break;
                default: throw ERROR( "invalid test operand descriptor" );
            }

            instr.push_back_operand( operand, descriptor );
        }

        return instr;
    }

    void successors( u32 function, u32 block, std::initializer_list< u32 > targets )
    {
        add_successors( program, function, block, targets );
    }

    sala::Program program;
};

} // namespace sala::sym::test
