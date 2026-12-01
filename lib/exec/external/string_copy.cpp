#include "exec/external/scan.hpp"


namespace sala::sym::exec
{

void Executor::copy_step( State &state )
{
    switch ( state.external->copy_scan().phase )
    {
        case CopyPhase::Read:  return copy_read( state );
        case CopyPhase::Check: return copy_prepare( state );
        case CopyPhase::Write: return copy_write( state );
    }

    UNREACHABLE();
}

void Executor::copy_read( State &state )
{
    const auto read_source = [ & ]( State &reading )
    {
        const auto scan = reading.external->copy_scan();
        scan_load( reading, scan.source, scan.offset,
            [ & ]( State &next, const Expr &byte )
            {
                copy_source_byte( next, byte );
            } );
    };

    if ( state.external->copy_scan().kind == CopyKind::Strcpy )
        return read_source( state );

    const auto scan = state.external->copy_scan();
    const auto offset = _ctx.bv_val( scan.offset, _memory.layout().ptr_bits );
    const auto exhausted = [ & ]( State &done )
    {
        if ( done.external->copy_scan().offset == 0 )
        {
            return scan_finish( done, _memory.layout().ptr_bits / 8,
                done.external->copy_scan().target );
        }

        copy_source_done( done, done.external->copy_scan().offset );
    };

    scan_branch( state, ult( offset, scan.length ), exhausted, read_source );
}

void Executor::copy_source_byte( State &state, const Expr &byte )
{
    const auto terminated = [ & ]( State &done )
    {
        if ( done.external->copy_scan().offset == _memory.layout().max() )
        {
            return fail( done, mem::ResourceLimit(
                "string length exceeds the scan cursor" ), _ctx.TRUE );
        }

        copy_source_done( done, done.external->copy_scan().offset + 1 );
    };

    scan_branch( state, byte == _ctx.bv_zero( 8 ),
        [ & ]( State &next ) { scan_next( next ); }, terminated );
}

void Executor::copy_source_done( State &state, u64 bytes )
{
    auto &scan = state.external->copy_scan();
    scan.source_bytes = bytes;
    scan.offset = 0;
    scan.phase = CopyPhase::Check;

    State *successors[] = { &state };
    update_search( state, successors );
}

void Executor::copy_prepare( State &state )
{
    const auto scan = state.external->copy_scan();
    const auto bits = _memory.layout().ptr_bits;
    const auto extent = scan.kind == CopyKind::Strncpy
        ? scan.length : _ctx.bv_val( scan.source_bytes, bits );
    const auto last = extent - _ctx.bv_one( bits );
    const auto room = _ctx.bv_val( _memory.layout().max(), bits ) - scan.target;

    scan_branch( state, ule( last, room ),
        [ & ]( State &wrapped )
        {
            fail( wrapped, mem::OutOfBounds(
                "string destination wraps the address space" ), _ctx.TRUE );
        },
        [ & ]( State &valid ) { copy_overlap( valid ); } );
}

void Executor::copy_overlap( State &state )
{
    const auto scan = state.external->copy_scan();
    const auto bits = _memory.layout().ptr_bits;
    const auto extent = scan.kind == CopyKind::Strncpy
        ? scan.length : _ctx.bv_val( scan.source_bytes, bits );
    const auto source_last = scan.source
        + _ctx.bv_val( scan.source_bytes - 1, bits );
    const auto destination_last = scan.target + extent - _ctx.bv_one( bits );
    const auto overlaps = ule( scan.target, source_last )
        && ule( scan.source, destination_last );

    scan_branch( state, overlaps,
        [ & ]( State &disjoint )
        {
            disjoint.external->copy_scan().phase = CopyPhase::Write;
            State *successors[] = { &disjoint };

            update_search( disjoint, successors );
        },
        [ & ]( State &overlapping )
        {
            fail( overlapping, mem::OverlappingCopy(
                "overlapping string copy" ), _ctx.TRUE );
        } );
}

void Executor::copy_write( State &state )
{
    const auto scan = state.external->copy_scan();
    const auto bits = _memory.layout().ptr_bits;
    const auto extent = scan.kind == CopyKind::Strncpy
        ? scan.length : _ctx.bv_val( scan.source_bytes, bits );
    const auto offset = _ctx.bv_val( scan.offset, bits );

    scan_branch( state, ult( offset, extent ),
        [ & ]( State &done )
        {
            const auto destination = done.external->copy_scan().target;
            scan_finish( done, bits / 8, destination );
        },
        [ & ]( State &writing ) { copy_emit( writing ); } );
}

void Executor::copy_emit( State &state )
{
    const auto scan = state.external->copy_scan();
    if ( scan.offset >= scan.source_bytes )
        return copy_store( state, _ctx.bv_zero( 8 ) );

    scan_load( state, scan.source, scan.offset,
        [ & ]( State &writing, const Expr &byte )
        {
            copy_store( writing, byte );
        } );
}

void Executor::copy_store( State &state, const Expr &byte )
{
    const auto scan = state.external->copy_scan();
    const auto destination = scan.target
        + _ctx.bv_val( scan.offset, _memory.layout().ptr_bits );

    for ( auto &outcome : _memory.store( state, destination, 1, byte ) )
    {
        if ( !outcome.result.has_value() )
        {
            fail( *outcome.state, std::move( outcome.result.error() ),
                std::move( outcome.guard ) );
        }
        else
            scan_next( *outcome.state );
    }
}

} // namespace sala::sym::exec
