#pragma once

#include "exec/state.hpp"
#include "exec/fixture/external.hpp"
#include "mem/fixture/memory.hpp"


namespace sala::sym::test
{

struct GlobalBindingsFixture : MemoryFixture
{
    explicit GlobalBindingsFixture( u32 bits,
        exec::StateManager::ReleaseObserver before_release = {} )
        : MemoryFixture( bits )
        , states( stats, std::move( before_release ) )
    {}

    exec::State &create( u32 count )
    {
        auto &parent = states.create( memory.fork( state ) );
        exec::GlobalBindings bindings;
        for ( u32 i = 0; i < count; ++i )
        {
            bindings.constants.push_back( allocate( 1, mem::StorageDuration::Global ) );
            bindings.statics.push_back( allocate( 1, mem::StorageDuration::Global ) );
        }

        parent.global_bindings = make_ref< const exec::GlobalBindings >(
            std::move( bindings ) );
        parent.mem = memory.fork( state );

        return parent;
    }

    void store( exec::State &state, const Expr &address, u8 value )
    {
        accept( state.mem, memory.store( std::move( state.mem ), address,
            ctx.bv_val( value, 8 ), store_spec( 1 ) ) );
    }

    u64 load( exec::State &state, const Expr &address )
    {
        const auto value = accept( state.mem,
            memory.load( std::move( state.mem ), address, load_spec( 1 ) ) );
        const auto numeral = value.numeral_u64();

        SYMSALA_CHECK( numeral.has_value() );
        return *numeral;
    }

    ExecStatistics stats;
    exec::StateManager states;
};

struct GlobalProgramFixture : ExternalFixture
{
    explicit GlobalProgramFixture( u32 bits ) : ExternalFixture( bits )
    {
        config.fold_branches = false;
        const auto init = function( sala::Program::static_initializer_name(),
            { 1, pointer_bytes() } );
        const auto main = function();
        const auto input = external( "__VERIFIER_nondet_bool", { pointer_bytes() } );
        slot = global( 1 );
        const auto low = constant( 17, 1 );
        const auto high = constant( 41, 1 );
        const auto left = block( init );
        const auto right = block( init );

        emit( init, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        emit( init, 0, Opcode::CALL, "fl", { input, 1 } );
        emit( init, 0, Opcode::BRANCH, "l", { 0 } );
        auto &branch = program.function_ref( init ).basic_block_ref( 0 );

        branch.push_back_successor( left );
        branch.push_back_successor( right );
        emit( init, left, Opcode::COPY, "sc", { slot, low } );
        emit( init, left, Opcode::RET );
        emit( init, right, Opcode::COPY, "sc", { slot, high } );
        emit( init, right, Opcode::RET );
        emit( main, 0, Opcode::RET );
    }

    u64 global_value( const exec::State &state ) const
    {
        const auto address = state.globals().statics.at( slot ).numeral_u64();
        SYMSALA_CHECK( address.has_value() );
        const auto value = storage( state ).read( *address ).value.numeral_u64();
        SYMSALA_CHECK( value.has_value() );
        return *value;
    }

    u32 slot;
};

} // namespace sala::sym::test
