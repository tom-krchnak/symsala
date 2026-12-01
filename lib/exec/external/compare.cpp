#include "exec/external/scan.hpp"


namespace sala::sym::exec
{

void Executor::compare_step( State &state )
{
    const auto scan = state.external->string_scan();
    if ( scan.kind == StringKind::Strcmp )
        return compare_check( state );

    const auto offset = _ctx.bv_val( scan.offset, _memory.layout().ptr_bits );
    scan_branch( state, ult( offset, scan.length ),
        [ & ]( State &done ) { compare_finish( done ); },
        [ & ]( State &reading ) { compare_check( reading ); } );
}

void Executor::compare_check( State &state )
{
    const auto scan = state.external->string_scan();
    const auto room = _ctx.bv_val( _memory.layout().max() - scan.offset,
        _memory.layout().ptr_bits );
    scan_branch( state, ule( scan.left, room ) && ule( scan.right, room ),
        [ & ]( State &wrapped )
        {
            fail( wrapped, mem::OutOfBounds(
                "comparison wraps the address space" ), _ctx.TRUE );
        },
        [ & ]( State &reading ) { compare_read( reading ); } );
}

void Executor::compare_read( State &state )
{
    const auto scan = state.external->string_scan();
    const auto offset = _ctx.bv_val( scan.offset, _memory.layout().ptr_bits );
    for ( auto &left : _memory.load( state, scan.left + offset, 1 ) )
    {
        if ( !left.result.has_value() )
        {
            fail( *left.state, std::move( left.result.error() ),
                std::move( left.guard ) );
            continue;
        }
        attempt( *left.state, [ & ]
        {
            auto outcome = _memory.load( *left.state, scan.right + offset, 1 );
            for ( auto &right : outcome )
            {
                if ( !right.result.has_value() )
                {
                    fail( *right.state, std::move( right.result.error() ),
                        std::move( right.guard ) );
                    continue;
                }

                attempt( *right.state, [ & ]
                {
                    auto &current = right.state->external->string_scan();
                    const auto difference = zext( left.result.value(), 24 )
                        - zext( right.result.value(), 24 );
                    if ( current.kind == StringKind::Memcmp )
                    {
                        current.result = ite( current.result == _ctx.bv_zero( 32 ),
                            difference, current.result ).simplify();
                        ++current.offset;
                        State *successors[] = { right.state };
                        update_search( *right.state, successors );
                        return;
                    }

                    scan_branch( *right.state, left.result.value() != right.result.value()
                            || left.result.value() == _ctx.bv_zero( 8 ),
                        [ & ]( State &next ) { scan_next( next ); },
                        [ & ]( State &done ) { scan_finish( done, 4, difference ); } );
                } );
            }
        } );
    }
}

void Executor::compare_finish( State &state )
{
    const auto scan = state.external->string_scan();
    scan_finish( state, 4, scan.result );
}

} // namespace sala::sym::exec
