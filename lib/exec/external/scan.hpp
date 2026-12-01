#pragma once

#include "exec/exec.hpp"
#include "exec/branch/transitions.hpp"


namespace sala::sym::exec
{

template< typename False, typename True >
void Executor::scan_branch( State &state,
    const Expr &condition, False &&no, True &&yes )
{
    BranchTransitions branches( _states, _queries );
    for ( auto &arm : branches.apply( state, { condition, 0, 1 } ) )
    {
        if ( arm.failure )
            fail( *arm.state, std::move( *arm.failure ), std::move( arm.guard ) );
        else
        {
            attempt( *arm.state, [ & ]
            {
                if ( arm.block == 0 )
                    no( *arm.state );
                else
                    yes( *arm.state );
            } );
        }
    }
}

template< typename Action >
void Executor::scan_load( State &state,
    const Expr &base, u64 offset, Action &&action )
{
    ASSERT( offset <= _memory.layout().max() );

    const auto room = _ctx.bv_val( _memory.layout().max() - offset,
        _memory.layout().ptr_bits );

    scan_branch( state, ule( base, room ),
        [ & ]( State &wrapped )
        {
            fail( wrapped, mem::OutOfBounds(
                "string scan wraps the address space" ), _ctx.TRUE );
        },
        [ & ]( State &valid )
        {
            const auto address = base + _ctx.bv_val( offset, _memory.layout().ptr_bits );
            for ( auto &arm : _memory.load( valid, address, 1 ) )
            {
                if ( !arm.result.has_value() )
                    fail( *arm.state, std::move( arm.result.error() ), std::move( arm.guard ) );
                else
                    attempt( *arm.state, [ & ] { action( *arm.state, arm.result.value() ); } );
            }
        } );
}

} // namespace sala::sym::exec
