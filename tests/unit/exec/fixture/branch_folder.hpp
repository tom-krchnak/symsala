#pragma once

#include "framework.hpp"
#include "core/config.hpp"
#include "exec/branch/folder.hpp"
#include "exec/query/queries.hpp"
#include "expr/context.hpp"
#include "smt/context.hpp"


namespace sala::sym::test
{

struct BranchFolderFixture
{
    static ExecConfig configuration( u32 bits )
    {
        ExecConfig config;
        config.layout.ptr_bits = bits;
        config.output.enabled = false;
        return config;
    }

    static Program diamond( u32 bits )
    {
        sala::Program program;
        program.set_num_cpu_bits( bits );
        program.set_entry_function( 1 );
        program.push_back_function( sala::Program::static_initializer_name() )
            .push_back_basic_block().push_back_instruction().set_opcode( Opcode::RET );

        for ( const auto value : { 17, 29 } )
            program.push_back_constant().push_back_byte( value );

        auto &function = program.push_back_function( "main" );
        for ( u32 i = 0; i < 3; ++i )
            function.push_back_local_variable().set_num_bytes( 1 );
        for ( u32 i = 0; i < 4; ++i )
            function.push_back_basic_block();

        auto &root = function.basic_block_ref( 0 );
        auto &branch = root.push_back_instruction();
        branch.set_opcode( Opcode::BRANCH );
        branch.push_back_operand( 0, Descriptor::LOCAL );
        root.push_back_successor( 1 );
        root.push_back_successor( 2 );

        for ( u32 side = 0; side < 2; ++side )
        {
            auto &arm = function.basic_block_ref( side + 1 );
            auto &copy = arm.push_back_instruction();
            copy.set_opcode( Opcode::COPY );
            copy.push_back_operand( 1, Descriptor::LOCAL );
            copy.push_back_operand( side, Descriptor::CONSTANT );
            arm.push_back_instruction().set_opcode( Opcode::JUMP );
            arm.push_back_successor( 3 );
        }

        auto &join = function.basic_block_ref( 3 );
        auto &copy = join.push_back_instruction();
        copy.set_opcode( Opcode::COPY );
        copy.push_back_operand( 2, Descriptor::LOCAL );
        copy.push_back_operand( 1, Descriptor::LOCAL );
        join.push_back_instruction().set_opcode( Opcode::RET );
        return Program( std::move( program ) );
    }

    explicit BranchFolderFixture( u32 bits, bool initialize_right = true )
        : config( configuration( bits ) )
        , program( diamond( bits ) )
    {
        auto globals = make_ref< exec::GlobalBindings >();
        for ( u32 i = 0; i < 2; ++i )
        {
            const auto address = allocate();
            globals->constants.push_back( address );
            if ( i == 0 || initialize_right )
                store( address, i == 0 ? 17 : 29 );
        }
        state.global_bindings = std::move( globals );

        auto bindings = make_ref< exec::FrameBindings >();
        for ( u32 i = 0; i < 3; ++i )
        {
            const auto address = allocate();
            bindings->add_local( address );
            store( address, 99 );
        }
        state.frames.push_back( exec::Frame{
            .loc = { 1, 0, 0 }, .scope = state.new_scope(),
            .bindings = std::move( bindings )
        } );
        state.depth = 49;
        stats.eval.instructions = 13;
    }

    Expr allocate()
    {
        auto outcomes = memory.allocate( state,
            mem::AllocRequest{ .size = ctx.bv_one( config.layout.ptr_bits ) } );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes.front().result.has_value() );
        return outcomes.front().result.value().base;
    }

    void store( const Expr &address, u64 value )
    {
        auto outcomes = memory.store( state, address, 1, ctx.bv_val( value, 8 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes.front().result.has_value() );
    }

    Expr destination( const exec::State &image )
    {
        auto value = memory.probe_load( image, image.frame().local_address( 1 ), 1 );
        SYMSALA_CHECK( value );
        return *value;
    }

    ExecConfig config;
    Program program;
    Statistics stats;
    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();
    exec::StateManager states{ stats.exec };
    exec::Queries queries{ owner.solvers(), stats.solver };
    exec::MemoryAccess memory{ config, ctx, states, queries };
    exec::State &state = states.create( memory.initial() );
    exec::BranchFolder folder{ program, memory };
    Expr condition = ctx.fresh( "branch", ctx.bool_sort() );
    exec::eval::Branch branch{ condition, 1, 2 };
};

} // namespace sala::sym::test
