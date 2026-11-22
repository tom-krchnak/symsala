#pragma once

#include "framework.hpp"
#include "exec/instr/eval.hpp"

#include <initializer_list>


namespace sala::sym::test
{

struct EvaluatorFixture
{
    using Opcode     = sala::Instruction::Opcode;
    using Modifier   = sala::Instruction::Modifier;
    using Descriptor = sala::Instruction::Descriptor;

    EvaluatorFixture( std::initializer_list< u64 > local_sizes )
    {
        program.set_num_cpu_bits( 64 );
        program.set_entry_function( 0 );

        auto &function = program.push_back_function( "main" );
        function.push_back_basic_block();

        for ( const auto size : local_sizes )
            function.push_back_local_variable().set_num_bytes( size );

        memory = make_ptr< exec::MemoryAccess >( program, config, ctx );
        evaluator = make_ptr< exec::instr::Evaluator >( program, *memory );

        state = make_ptr< exec::State >( 0, memory->initial() );
        state->frames.emplace_back();

        for ( const auto size : local_sizes )
        {
            state->frame().locals.push_back( memory->allocate( *state,
                AllocRequest{ .size = ctx.bv_val( size, 64 ) } ) );
        }
    }

    void set_local( u32 index, const Expr &value )
    {
        memory->store( *state, state->frame().locals.at( index ), bytes( index ), value );
    }

    void set_local( u32 index, u64 value )
    {
        set_local( index, ctx.bv_val( value, bytes( index ) * 8 ) );
    }

    void add_unary( Opcode opcode, u32 destination, u32 source, Modifier modifier )
    {
        auto &instr = add( opcode, modifier );
        instr.push_back_operand( destination, Descriptor::LOCAL );
        instr.push_back_operand( source, Descriptor::LOCAL );
    }

    void add_binary( Opcode opcode, u32 destination, u32 lhs, u32 rhs, Modifier modifier )
    {
        auto &instr = add( opcode, modifier );
        instr.push_back_operand( destination, Descriptor::LOCAL );
        instr.push_back_operand( lhs, Descriptor::LOCAL );
        instr.push_back_operand( rhs, Descriptor::LOCAL );
    }

    Expr evaluate( u32 destination )
    {
        const auto instr = state->frame().instruction;
        const auto result = evaluator->step( *state );
        SYMSALA_CHECK( std::holds_alternative< exec::instr::Advance >( result ) );
        SYMSALA_CHECK_EQUAL( state->frame().instruction, instr );
        return memory->load( *state, state->frame().locals.at( destination ), bytes( destination ) );
    }

    Expr value( u64 value, u32 bits ) { return ctx.bv_val( value, bits ); }

    Program program;
    ExecConfig config;

    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();

    smt::SolverFactory &solvers = owner.solvers();
    smt::Solver solver = solvers.create();

    ptr< exec::MemoryAccess > memory;
    ptr< exec::instr::Evaluator > evaluator;
    ptr< exec::State > state;

private:

    u64 bytes( u32 index ) const
    {
        const auto &func = program.functions().at( 0 );
        return func.local_variables().at( index ).num_bytes();
    }

    Instr &add( Opcode opcode, Modifier modifier )
    {
        auto &func  = program.function_ref( 0 );
        auto &block = func.basic_block_ref( 0 );
        auto &instr = block.push_back_instruction();

        instr.set_opcode( opcode );
        instr.set_modifier( modifier );

        return instr;
    }
};

} // namespace sala::sym::test
