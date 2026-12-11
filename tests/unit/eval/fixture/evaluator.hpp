#pragma once

#include "framework.hpp"
#include "smt_be/provider.hpp"
#include "eval/fixture/evaluator_driver.hpp"
#include "eval/fixture/memory_driver.hpp"
#include "exec/query/queries.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory_inspection.hpp"
#include "fixture/solver.hpp"

#include <initializer_list>


namespace sala::sym::test
{

template< typename T >
bool result_is( const exec::eval::Result &result )
{
    return std::holds_alternative< T >( result );
}

struct EvaluatorFixture : MemoryInspection
{
    u64 pointer_bytes() const { return test::pointer_bytes( config.layout.ptr_bits ); }

    Expr symbolic_pointer( std::string_view name = "address" )
    {
        return test::symbolic_pointer( ctx, config.layout, name );
    }

    bool feasible( const exec::State &state )
    {
        return test::feasible( queries, state );
    }

    using Opcode     = sala::Instruction::Opcode;
    using Modifier   = sala::Instruction::Modifier;
    using Descriptor = sala::Instruction::Descriptor;

    struct Operand
    {
        u32 index;
        Descriptor descriptor;
    };

    template< typename T >
    using il = std::initializer_list< T >;

    EvaluatorFixture( il< u64 > local_sizes = {},
        il< il< u8 > > constants = {}, unsigned pointer_bits = 64,
        ptr< smt::backend::Provider > provider = {} )
        : owner( provider ? std::move( provider ) : smt::make_z3() )
    {
        program.set_num_cpu_bits( pointer_bits );
        config.layout.ptr_bits = pointer_bits;
        program.set_entry_function( 0 );
        add_function( local_sizes );

        memory = make_ptr< MemoryDriver >( Program( program ),
            config, ctx, states, queries );
        evaluator = make_ptr< EvaluatorDriver >( program, *memory, _stats.eval );

        state = &states.create( memory->initial() );
        enter( 0 );

        auto bindings = make_ref< exec::GlobalBindings >();
        for ( const auto bytes : constants )
        {
            auto &constant = program.push_back_constant();
            for ( const auto byte : bytes )
                constant.push_back_byte( byte );

            const auto address = allocate( bytes.size(), mem::StorageDuration::Global );
            bindings->constants.push_back( address );
            u64 offset = 0;
            for ( const auto byte : bytes )
            {
                const auto pointer = address + ctx.bv_val( offset++, pointer_bits );
                memory->store( *state, pointer, 1, ctx.bv_val( byte, 8 ) );
            }
        }
        state->global_bindings = std::move( bindings );
    }

    u32 add_function( il< u64 > local_sizes = {}, il< u64 > parameter_sizes = {} )
    {
        const auto index = static_cast< u32 >( program.functions().size() );
        auto &function = program.push_back_function( "function_" + std::to_string( index ) );
        function.push_back_basic_block();

        for ( const auto size : local_sizes )
            function.push_back_local_variable().set_num_bytes( size );
        for ( const auto size : parameter_sizes )
            function.push_back_parameter().set_num_bytes( size );

        return index;
    }

    void enter( u32 function_index )
    {
        exec::Frame frame{ .loc = { .func = function_index }, .scope = state->new_scope() };
        const auto &function = program.functions().at( function_index );
        auto bindings = make_ref< exec::FrameBindings >();
        for ( const auto &parameter : function.parameters() )
        {
            bindings->add_parameter( allocate( parameter.num_bytes(),
                mem::StorageDuration::Stack, frame.scope ) );
        }

        for ( const auto &local : function.local_variables() )
        {
            bindings->add_local( allocate( local.num_bytes(),
                mem::StorageDuration::Stack, frame.scope ) );
        }

        frame.bindings = std::move( bindings );
        state->frames.push_back( std::move( frame ) );
    }

    void leave()
    {
        memory->retire_frame( *state );
        state->frames.pop_back();
    }

    Instr &add( Opcode opcode, il< Operand > operands = {},
        Modifier modifier = Modifier::NONE, u32 block_id = 0 )
    {
        auto &function = program.function_ref( state->frame().loc.func );
        auto &block = function.basic_block_ref( block_id );
        auto &instr = block.push_back_instruction();

        instr.set_opcode( opcode );
        instr.set_modifier( modifier );
        for ( const auto operand : operands )
            instr.push_back_operand( operand.index, operand.descriptor );

        return instr;
    }

    void add_unary( Opcode opcode, u32 destination, u32 source, Modifier modifier )
    {
        add( opcode, { { destination, Descriptor::LOCAL },
            { source, Descriptor::LOCAL } }, modifier );
    }

    void add_binary( Opcode opcode, u32 destination, u32 lhs, u32 rhs, Modifier modifier )
    {
        add( opcode, { { destination, Descriptor::LOCAL },
            { lhs, Descriptor::LOCAL }, { rhs, Descriptor::LOCAL } }, modifier );
    }

    u32 add_block()
    {
        auto &function = program.function_ref( state->frame().loc.func );
        const auto index = static_cast< u32 >( function.basic_blocks().size() );
        function.push_back_basic_block();
        return index;
    }

    void successors( u32 block, il< u32 > values )
    {
        auto &function = program.function_ref( state->frame().loc.func );
        for ( const auto value : values )
            function.basic_block_ref( block ).push_back_successor( value );
    }

    void pc( u32 block, u32 instr )
    {
        auto &loc = state->frame().loc;
        loc.block = block;
        loc.instr = instr;
    }

    Expr local( u32 index ) const { return state->frame().locals().at( index ); }
    Expr parameter( u32 index ) const { return state->frame().params().at( index ); }

    u32 add_parameter( u64 size )
    {
        auto &function = program.function_ref( state->frame().loc.func );
        const auto index = static_cast< u32 >( function.parameters().size() );

        function.push_back_parameter().set_num_bytes( size );
        auto bindings = make_ref< exec::FrameBindings >( state->frame().addresses() );
        bindings->add_parameter( allocate( size,
            mem::StorageDuration::Stack, state->frame().scope ) );
        state->frame().bindings = std::move( bindings );

        return index;
    }

    u32 add_static( u64 size )
    {
        const auto index = static_cast< u32 >( program.static_variables().size() );
        program.push_back_static_variable().set_num_bytes( size );
        auto bindings = make_ref< exec::GlobalBindings >( state->globals() );
        bindings->statics.push_back( allocate( size, mem::StorageDuration::Global ) );
        state->global_bindings = std::move( bindings );
        return index;
    }

    void add_storage( Descriptor descriptor, il< u64 > sizes )
    {
        for ( const auto size : sizes )
        {
            if ( descriptor == Descriptor::PARAMETER )
                add_parameter( size );
            else if ( descriptor == Descriptor::STATIC )
                add_static( size );
        }
    }

    void set_storage( Descriptor descriptor, u32 index, u64 value )
    {
        if ( descriptor == Descriptor::LOCAL )
            set_local( index, value );
        else if ( descriptor == Descriptor::PARAMETER )
            set_parameter( index, value );
        else if ( descriptor == Descriptor::STATIC )
        {
            const auto size = program.static_variables().at( index ).num_bytes();
            memory->store( *state, state->globals().statics.at( index ),
                size, ctx.bv_val( value, size * 8 ) );
        }
        else
            throw ERROR( "fixture storage is not writable" );
    }

    void set_parameter( u32 index, u64 value )
    {
        const auto &function = program.functions().at( state->frame().loc.func );
        const auto size = function.parameters().at( index ).num_bytes();
        memory->store( *state, parameter( index ), size, ctx.bv_val( value, size * 8 ) );
    }

    void set_local( u32 index, const Expr &value )
    {
        memory->store( *state, local( index ), bytes( index ), value );
    }

    void set_local( u32 index, u64 value )
    {
        set_local( index, ctx.bv_val( value, bytes( index ) * 8 ) );
    }

    Expr evaluate( u32 destination )
    {
        const auto instr = state->frame().loc.instr;
        const auto result = evaluator->step( *state );
        SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = state->frame().loc.instr,
            .expected = instr,
        } );
        return memory->load( *state, local( destination ), bytes( destination ) );
    }

    Expr value( u64 value, u32 bits ) { return ctx.bv_val( value, bits ); }

    sala::Program program;
    ExecConfig config;
    Statistics _stats;

    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();

    smt::SolverFactory &solvers = owner.solvers();
    smt::Solver solver = solvers.create();
    exec::Queries queries{ solvers, _stats.solver };

    ptr< MemoryDriver > memory;
    ptr< EvaluatorDriver > evaluator;
    exec::StateManager states{ _stats.exec };
    exec::State *state = nullptr;

private:

    Expr allocate( u64 size,
        mem::StorageDuration duration = mem::StorageDuration::Heap,
        opt< mem::ScopeId > scope = {} )
    {
        const auto size_bv = ctx.bv_val( size, program.num_cpu_bits() );
        mem::AllocRequest request
        {
            .size = size_bv,
            .duration = duration,
            .scope = scope
        };

        return memory->allocate( *state, request );
    }

    u64 bytes( u32 index ) const
    {
        const auto &function = program.functions().at( state->frame().loc.func );
        return function.local_variables().at( index ).num_bytes();
    }
};

template< typename T >
const T &result_as( const exec::eval::Result &result )
{
    const auto *value = std::get_if< T >( &result );
    SYMSALA_CHECK( value );
    return *value;
}

template< typename T >
const T &result_as( const exec::eval::Result && ) = delete;

} // namespace sala::sym::test
