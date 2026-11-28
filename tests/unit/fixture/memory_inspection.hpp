#pragma once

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
