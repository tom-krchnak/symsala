#include "exec/exec.hpp"
#include "exec/branch/transitions.hpp"


namespace sala::sym::exec
{

void Executor::handle( State &state, eval::FloatToInt &&conversion )
{
    BranchTransitions branches( _states, _queries );
    auto outcomes = branches.apply( state, { conversion.valid, 0, 1 } );

    if ( outcomes.empty() )
    {
        update_search( state, {} );
        return;
    }

    for ( auto &outcome : outcomes )
    {
        if ( outcome.failure )
        {
            fail( *outcome.state, std::move( *outcome.failure ),
                std::move( outcome.guard ) );
            continue;
        }

        if ( outcome.block == 0 )
        {
            fail( *outcome.state, mem::Unsupported( "floating-to-integer"
                " conversion is undefined for NaN, infinity or out-of-range"
                " result" ), _ctx.TRUE );
            continue;
        }

        attempt( *outcome.state, [ & ]
        {
            for ( auto &stored : _memory.store( *outcome.state,
                conversion.destination, conversion.bytes, conversion.value ) )
            {
                if ( !stored.result.has_value() )
                {
                    fail( *stored.state, std::move( stored.result.error() ),
                        std::move( stored.guard ) );
                }
                else
                    handle( *stored.state, eval::Advance{} );
            }
        } );
    }
}

} // namespace sala::sym::exec
