#pragma once

#include "framework.hpp"
#include "mem/data.hpp"
#include "exec/state.hpp"


namespace sala::sym::test
{

struct MemoryInspection
{
    static mem::Data &data( mem::State &state )
    {
        return mem::memory_data( state );
    }

    static const mem::Data &data( const mem::State &state )
    {
        return mem::memory_data( state );
    }

    static mem::Data &data( exec::State &state )
    {
        return data( state.mem );
    }

    static const mem::Data &data( const exec::State &state )
    {
        return data( state.mem );
    }

    template< typename State >
    static auto &allocator( State &state )
    {
        return data( state ).allocator;
    }

    template< typename State >
    static auto &storage( State &state )
    {
        return data( state ).storage;
    }

    template< typename State >
    static u64 read_concrete_le( const State &state, const Expr &slot, u32 bytes )
    {
        SYMSALA_CHECK( bytes <= sizeof( u64 ) );
        const auto address = slot.numeral_u64();
        SYMSALA_CHECK( address );

        const auto &backing = storage( state );
        u64 value = 0;
        for ( u32 i = 0; i < bytes; ++i )
        {
            const auto cell = backing.read( *address + i );
            SYMSALA_CHECK( cell.initialized.is_true() );
            const auto byte = cell.value.numeral_u64();
            SYMSALA_CHECK( byte );
            value |= *byte << ( 8 * i );
        }

        return value;
    }

    template< typename State >
    static Expr live_base( const State &state,
        TargetLayout layout, const Expr &base )
    {
        auto &ctx = base.ctx();
        auto view = allocator( state );

        view.promote( ctx, layout );
        auto live = ctx.FALSE;

        for ( const auto &record : view.symbolic().allocations() )
            live = live || ( record.present && record.alive && base == record.base );

        return live.simplify();
    }
};

} // namespace sala::sym::test
