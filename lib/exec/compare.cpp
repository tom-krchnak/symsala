#include "exec/exec.hpp"
#include "exec/branch.hpp"

#include <limits>


namespace sala::sym::exec
{

void Executor::compare_step( State &state )
{
    ASSERT( state.comparison && state.depth != std::numeric_limits< u64 >::max() );
    ++state.depth;
    if constexpr ( Statistics::enabled )
        ++_stats.eval.instructions;

    const auto scan = *state.comparison;
    const auto bits = _memory.layout().ptr_bits;
    const auto offset = _ctx.bv_val( scan.offset, bits );
    const auto more = ult( offset, scan.length );
    BranchTransitions branches( _states, _queries );
    for ( auto &arm : branches.apply( state, { more, 0, 1 } ) )
    {
        if ( arm.failure )
        {
            fail( *arm.state, std::move( *arm.failure ), std::move( arm.guard ) );
            continue;
        }
        attempt( *arm.state, [ & ]
        {
            if ( arm.block == 0 )
                return compare_finish( *arm.state );

            // Check addition before using pointer-width arithmetic: a wrapped
            // address must not become a valid low-address alias.
            const auto room = _ctx.bv_val( _memory.layout().max() - scan.offset, bits );
            const auto valid = ule( scan.left, room ) && ule( scan.right, room );
            for ( auto &checked : branches.apply( *arm.state, { valid, 0, 1 } ) )
            {
                if ( checked.failure )
                    fail( *checked.state, std::move( *checked.failure ),
                        std::move( checked.guard ) );
                else if ( checked.block == 0 )
                    fail( *checked.state, mem::OutOfBounds( "comparison wraps the address space" ),
                        std::move( checked.guard ) );
                else
                    attempt( *checked.state, [ & ] { compare_read( *checked.state ); } );
            }
        } );
    }
}

void Executor::compare_read( State &state )
{
    const auto scan = *state.comparison;
    const auto offset = _ctx.bv_val( scan.offset, _memory.layout().ptr_bits );
    for ( auto &left : _memory.load( state, scan.left + offset, 1 ) )
    {
        if ( !left.result.has_value() )
        {
            fail( *left.state, std::move( left.result.error() ), std::move( left.guard ) );
            continue;
        }
        attempt( *left.state, [ & ]
        {
            for ( auto &right : _memory.load( *left.state, scan.right + offset, 1 ) )
            {
                if ( !right.result.has_value() )
                {
                    fail( *right.state, std::move( right.result.error() ),
                        std::move( right.guard ) );
                    continue;
                }
                attempt( *right.state, [ & ]
                {
                    auto &current = *right.state->comparison;
                    const auto difference = zext( left.result.value(), 24 )
                        - zext( right.result.value(), 24 );
                    // Keep the first unsigned-byte difference, but validate all
                    // requested bytes even after the result is already known.
                    current.result = ite( current.result == _ctx.bv_zero( 32 ),
                        difference, current.result ).simplify();
                    ++current.offset;
                    State *successors[] = { right.state };
                    update_search( *right.state, successors );
                } );
            }
        } );
    }
}

void Executor::compare_finish( State &state )
{
    const auto scan = *state.comparison;
    for ( auto &arm : _memory.store( state, scan.destination, 4, scan.result ) )
    {
        if ( arm.result.has_value() )
        {
            arm.state->comparison.reset();
            handle( *arm.state, eval::Advance{} );
        }
        else
            fail( *arm.state, std::move( arm.result.error() ), std::move( arm.guard ) );
    }
}

} // namespace sala::sym::exec
