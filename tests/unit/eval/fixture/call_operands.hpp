#pragma once

#include "exec/fixture/query_failure.hpp"
#include "core/config.hpp"
#include "exec/eval/eval.hpp"


namespace sala::sym::test
{

struct CallOperandsFixture : QueryFailureFixture
{
    static constexpr u64 constant_count = 16;

    static u64 bytes( u64 index ) { return u64( 1 ) << ( index % 4 ); }
    static u64 value( u64 index ) { return 11 * ( index + 1 ); }

    static ExecConfig configuration( u32 bits )
    {
        ExecConfig config;
        config.layout.ptr_bits = bits;
        config.output.enabled = false;
        return config;
    }

    static Program make_program( u32 bits, u64 arguments )
    {
        sala::Program program;
        program.set_num_cpu_bits( bits );
        program.set_entry_function( 1 );

        program.push_back_function( sala::Program::static_initializer_name() )
            .push_back_basic_block().push_back_instruction()
            .set_opcode( Opcode::RET );

        program.push_back_function( "main" ).push_back_basic_block();
        auto &callee = program.push_back_function( "callee" );
        callee.set_external( true );

        for ( u64 i = 0; i < arguments; ++i )
        {
            auto &p = callee.push_back_parameter();
            p.set_num_bytes( bytes( i % constant_count ) );
        }

        for ( u64 i = 0; i < constant_count; ++i )
        {
            auto &constant = program.push_back_constant();
            for ( u64 byte = 0; byte < bytes( i ); ++byte )
            {
                const u8 val = value( i ) >> ( 8 * byte );
                constant.push_back_byte( val );
            }
        }

        auto &block = program.function_ref( 1 ).basic_block_ref( 0 );
        auto &call = block.push_back_instruction();

        call.set_opcode( Opcode::CALL );
        call.push_back_operand( 2, Descriptor::FUNCTION );

        for ( u64 i = 0; i < arguments; ++i )
            call.push_back_operand( i % constant_count, Descriptor::CONSTANT );

        block.push_back_instruction().set_opcode( Opcode::RET );

        return Program( std::move( program ) );
    }

    CallOperandsFixture( u32 bits, u64 arguments )
        : config( configuration( bits ) )
        , program( make_program( bits, arguments ) )
        , arguments( arguments )
    {
        auto bindings = make_ref< exec::GlobalBindings >();
        for ( u64 i = 0; i < constant_count; ++i )
        {
            const auto address = allocate( bytes( i ) );
            auto stored = memory.store( state, address, bytes( i ),
                ctx.bv_val( value( i ), bytes( i ) * 8 ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = stored.size(),
                .expected = 1u,
            } );
            SYMSALA_CHECK( stored.front().result.has_value() );

            bindings->constants.push_back( address );
        }

        state.global_bindings = std::move( bindings );
        state.frames.push_back( exec::Frame{
            .loc = { 1, 0, 0 }, .scope = state.new_scope()
        } );
        state.depth = 13;
    }

    Expr allocate( u64 size )
    {
        auto request = mem::AllocRequest{
            .size = ctx.bv_val( size, config.layout.ptr_bits ),
            .duration = mem::StorageDuration::Global
        };

        auto outcomes = memory.allocate( state, request );
        SYMSALA_CHECK_EQUAL( {
            .actual = outcomes.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( outcomes.front().result.has_value() );

        return outcomes.front().result.value().base;
    }

    void replace_address( u64 index, Expr address )
    {
        auto bindings = make_ref< exec::GlobalBindings >( state.globals() );
        bindings->constants.at( index ) = std::move( address );
        state.global_bindings = std::move( bindings );
    }

    void check_call( const exec::eval::Outcome &outcome )
    {
        const auto &call = result_as< exec::eval::Call >( outcome.result );

        SYMSALA_CHECK_EQUAL( {
            .actual = call.function,
            .expected = 2u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = call.args.size(),
            .expected = arguments,
        } );

        for ( u64 i = 0; i < arguments; ++i )
        {
            const auto index = i % constant_count;

            SYMSALA_CHECK( call.args[ i ].is_bv() );
            SYMSALA_CHECK_EQUAL( {
                .actual = call.args[ i ].width(),
                .expected = bytes( index ) * 8,
            } );

            const auto numeral = call.args[ i ].numeral_u64();
            if ( numeral )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = *numeral,
                    .expected = value( index ),
                } );
            }
            else
            {
                const auto expected = ctx.bv_val(
                    value( index ), bytes( index ) * 8 );

                const auto matches = queries.must_be_true(
                    call.args[ i ] == expected,
                    outcome.state->path_cond.constraints() );

                SYMSALA_CHECK( matches.has_value() );
                SYMSALA_CHECK( matches.value() );
            }
        }
    }

    void check_unhandled( const exec::State &image )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = image.status(),
            .expected = exec::State::Status::Running,
        } );
        SYMSALA_CHECK( !image.terminal );
        SYMSALA_CHECK_EQUAL( {
            .actual = image.frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = image.depth,
            .expected = 14u,
        } );
    }

    ExecConfig config;
    Program program;
    u64 arguments;
    exec::StateManager states{ _stats.exec };
    exec::MemoryAccess memory{ config, ctx, states, queries };
    exec::State &state = states.create( memory.initial() );
    exec::eval::Evaluator evaluator{ program, memory, _stats.eval };
};

} // namespace sala::sym::test
