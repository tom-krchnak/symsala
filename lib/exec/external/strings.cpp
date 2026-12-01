#include "exec/external/scan.hpp"

#include <limits>


namespace sala::sym::exec
{

void Executor::external_step( State &state )
{
    ASSERT( state.comparison.has_value() );
    ASSERT( state.depth != std::numeric_limits< u64 >::max() );

    ++state.depth;
    if constexpr ( Statistics::enabled )
        ++_stats.eval.instructions;

    switch ( state.comparison->kind )
    {
        case ScanKind::Memcmp:
        case ScanKind::Strcmp:
        case ScanKind::Strncmp:
            return compare_step( state );
        case ScanKind::Strlen:
        case ScanKind::Strchr:
        case ScanKind::Strrchr:
            return string_step( state );
        case ScanKind::Strstr:
            return substring_step( state );
        case ScanKind::Strcpy:
        case ScanKind::Strncpy:
            return copy_step( state );
    }
    UNREACHABLE();
}

void Executor::scan_next( State &state, bool matched )
{
    auto &index = matched ? state.comparison->matched : state.comparison->offset;
    if ( index == _memory.layout().max() )
    {
        return fail( state, mem::OutOfBounds(
            "unterminated string wraps the address space" ), _ctx.TRUE );
    }

    ++index;
    State *successors[] = { &state };

    update_search( state, successors );
}

void Executor::scan_finish( State &state, u64 bytes, const Expr &value )
{
    const auto destination = state.comparison->destination;
    for ( auto &arm : _memory.store( state, destination, bytes, value ) )
    {
        if ( arm.result.has_value() )
        {
            arm.state->comparison.reset();
            handle( *arm.state, eval::Advance{} );
        }
        else
        {
            fail( *arm.state, std::move( arm.result.error() ),
                std::move( arm.guard ) );
        }
    }
}

void Executor::string_step( State &state )
{
    const auto scan = *state.comparison;
    const auto bits = _memory.layout().ptr_bits;
    const auto bytes = bits / 8;
    scan_load( state, scan.left, scan.offset,
        [ & ]( State &reading, const Expr &byte )
        {
            const auto terminator = byte == _ctx.bv_zero( 8 );
            const auto address = scan.left + _ctx.bv_val( scan.offset, bits );

            if ( scan.kind == ScanKind::Strlen )
            {
                scan_branch( reading, terminator,
                    [ & ]( State &next ) { scan_next( next ); },
                    [ & ]( State &done )
                    {
                        scan_finish( done, bytes,
                            _ctx.bv_val( scan.offset, bits ) );
                    } );
                return;
            }

            const auto match = byte == scan.character;
            if ( scan.kind == ScanKind::Strrchr )
            {
                reading.comparison->result = ite( match,
                    address, scan.result ).simplify();

                scan_branch( reading, terminator,
                    [ & ]( State &next ) { scan_next( next ); },
                    [ & ]( State &done )
                    {
                        const auto result = done.comparison->result;
                        scan_finish( done, bytes, result );
                    } );
                return;
            }

            scan_branch( reading, match || terminator,
                [ & ]( State &next ) { scan_next( next ); },
                [ & ]( State &done )
                {
                    scan_finish( done, bytes,
                        ite( match, address, _ctx.bv_zero( bits ) ).simplify() );
                } );
        } );
}

void Executor::substring_step( State &state )
{
    const auto scan = *state.comparison;
    const auto max = _memory.layout().max();
    if ( scan.matched > max - scan.offset )
    {
        return fail( state, mem::OutOfBounds(
            "substring scan wraps the address space" ), _ctx.TRUE );
    }

    scan_load( state, scan.right, scan.matched,
        [ & ]( State &reading, const Expr &needle )
        {
            substring_needle( reading, needle );
        } );
}

void Executor::substring_needle( State &state, const Expr &needle )
{
    const auto examine_candidate = [ & ]( State &candidate )
    {
        const auto scan = *candidate.comparison;
        scan_load( candidate, scan.left, scan.offset + scan.matched,
            [ & ]( State &examining, const Expr &byte )
            {
                substring_match( examining, needle, byte );
            } );
    };
    const auto found = [ & ]( State &done )
    {
        const auto scan = *done.comparison;
        const auto bits = _memory.layout().ptr_bits;

        scan_finish( done, bits / 8,
            scan.left + _ctx.bv_val( scan.offset, bits ) );
    };

    scan_branch( state, needle == _ctx.bv_zero( 8 ),
        examine_candidate, found );
}

void Executor::substring_match( State &state,
    const Expr &needle, const Expr &byte )
{
    const auto mismatch = [ & ]( State &next )
    {
        substring_mismatch( next, byte );
    };
    const auto matching = [ & ]( State &next )
    {
        scan_next( next, true );
    };

    scan_branch( state, byte == needle, mismatch, matching );
}

void Executor::substring_mismatch( State &state, const Expr &byte )
{
    const auto next_candidate = [ & ]( State &next )
    {
        next.comparison->matched = 0;
        scan_next( next );
    };
    const auto not_found = [ & ]( State &done )
    {
        const auto bits = _memory.layout().ptr_bits;
        scan_finish( done, bits / 8, _ctx.bv_zero( bits ) );
    };

    scan_branch( state, byte == _ctx.bv_zero( 8 ), next_candidate, not_found );
}

} // namespace sala::sym::exec
