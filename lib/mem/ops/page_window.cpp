#include "mem/ops/page_window.hpp"
#include "mem/ops/address_bounds.hpp"
#include "mem/storage/bytes.hpp"

#include <algorithm>
#include <array>
#include <limits>

namespace sala::sym::mem::ops
{
namespace
{

u64 unsigned_max( u32 bits )
{
    return std::numeric_limits< u64 >::max() >> ( 64 - bits );
}

AddressBounds bounds( const Expr &term, u32 &budget )
{
    const AddressBounds full{ 0, unsigned_max( term.width() ) };
    if ( !budget )
        return full;
    --budget;

    if ( const auto literal = term.numeral_u64() )
        return { *literal, *literal };

    const auto count = term.child_count();
    if ( count > budget )
        return full;

    switch ( term.op() )
    {
        case Expr::Op::ZExt:
            return bounds( term.child( 0 ), budget );
        case Expr::Op::BVAnd:
        {
            auto high = full.high;
            budget -= count;
            for ( u32 i = 0; i < count; ++i )
                if ( const auto mask = term.child( i ).numeral_u64() )
                    high &= *mask;
            return { 0, high };
        }
        case Expr::Op::Add:
        {
            AddressBounds sum{ 0, 0 };
            for ( u32 i = 0; i < count; ++i )
            {
                const auto part = bounds( term.child( i ), budget );
                if ( part.high > full.high - sum.high )
                    return full;
                sum.low += part.low;
                sum.high += part.high;
            }
            return sum;
        }
        case Expr::Op::Concat:
        {
            auto result = bounds( term.child( 0 ), budget );
            for ( u32 i = 1; i < count; ++i )
            {
                const auto child = term.child( i );
                const auto part = bounds( child, budget );
                result.low = ( result.low << child.width() ) | part.low;
                result.high = ( result.high << child.width() ) | part.high;
            }
            return result;
        }
        case Expr::Op::Ite:
        {
            const auto yes = bounds( term.child( 1 ), budget );
            const auto no = bounds( term.child( 2 ), budget );
            return { std::min( yes.low, no.low ), std::max( yes.high, no.high ) };
        }
        default:
            return full;
    }
}

Expr choose( const Expr &condition, const Expr &yes, const Expr &no )
{
    return yes.identical( no ) ? yes : ite( condition, yes, no );
}

opt< Expr > consecutive_read( view< StorageByte > cells, const Expr &start, u64 base )
{
    const auto &first = cells.front();
    if ( !first.initialized.is_true() || first.value.op() != Expr::Op::Select )
        return {};

    const auto root = first.value.child( 0 );
    const auto index = first.value.child( 1 ).numeral_u64();
    const auto bits = start.width();
    const bool invalid_index_range = !index || root.sort().index_width() != bits
        || cells.size() - 1 > unsigned_max( bits ) - *index;
    if ( invalid_index_range )
        return {};

    for ( u64 i = 1; i < cells.size(); ++i )
    {
        const auto &cell = cells[ i ];
        const bool breaks_sequence = !cell.initialized.is_true()
            || cell.value.op() != Expr::Op::Select
            || !cell.value.child( 0 ).identical( root )
            || cell.value.child( 1 ).numeral_u64() != *index + i;
        if ( breaks_sequence )
            return {};
    }

    auto &ctx = start.ctx();
    const auto offset = start - ctx.bv_val( base, bits );

    return select( root, ( offset + ctx.bv_val( *index, bits ) ).simplify() );
}

} // namespace

AddressBounds address_bounds( const Expr &start )
{
    ASSERT( start.is_bv() && start.width() <= 64 );
    u32 budget = 64;
    return bounds( start, budget );
}

opt< PageWindow > PageWindow::find( const Expr &start, u64 bytes )
{
    if ( !bytes || !start.is_bv() || start.width() > 64 )
        return {};

    const auto [low, high] = address_bounds( start );
    const auto spread = high - low;
    const bool exceeds_window_limits = spread >= limit
        || bytes - 1 > unsigned_max( start.width() ) - high
        || bytes > std::numeric_limits< u64 >::max() - spread;
    if ( exceeds_window_limits )
        return {};

    return PageWindow( start, low, spread + 1, bytes );
}

StorageByte PageWindow::read( const ByteStorage &storage, u64 byte_offset ) const
{
    ASSERT( !storage.is_array() && byte_offset < _bytes );
    auto &ctx = _start.ctx();
    const auto bits = _start.width();
    std::array< StorageByte, limit > cells;
    for ( u64 i = 0; i < _starts; ++i )
        cells[ i ] = storage.read( _first + i + byte_offset );

    if ( auto value = consecutive_read( { cells.data(), _starts }, _start, _first ) )
        return { std::move( *value ), ctx.TRUE };

    const auto pick = [ & ]( auto &self, u64 lo, u64 hi ) -> StorageByte
    {
        if ( lo == hi )
            return cells[ lo ];

        const auto mid = ( lo + hi ) / 2;
        const auto left = self( self, lo, mid );
        const auto right = self( self, mid + 1, hi );
        const bool identical_cells = left.value.identical( right.value )
            && left.initialized.identical( right.initialized );
        if ( identical_cells )
            return left;

        const auto condition = ule( _start, ctx.bv_val( _first + mid, bits ) );
        return { choose( condition, left.value, right.value ),
            choose( condition, left.initialized, right.initialized ) };
    };

    return pick( pick, 0, _starts - 1 );
}

bool PageWindow::try_store( ByteStorage &storage, const Expr &value ) const
{
    if ( span() > limit || !storage.initialized_on_pages( _first, span() ) )
        return false;

    auto &ctx = _start.ctx();
    std::array< Expr, limit > starts, bytes;
    for ( u64 i = 0; i < _starts; ++i )
        starts[ i ] = _start == ctx.bv_val( _first + i, _start.width() );

    for ( u64 i = 0; i < _bytes; ++i )
        bytes[ i ] = value.extract( i * 8 + 7, i * 8 );

    for ( u64 i = 0; i < span(); ++i )
    {
        const auto address = _first + i;
        auto next = storage.read( address ).value;
        const auto first_start = i >= _bytes ? i - _bytes + 1 : 0;
        for ( u64 j = first_start; j <= std::min( i, _starts - 1 ); ++j )
            next = choose( starts[ j ], bytes[ i - j ], next );

        next = next.simplify();
        if ( const auto native = next.numeral_u64() )
            storage.write( address, static_cast< u8 >( *native ) );
        else
            storage.write( address, std::move( next ) );
    }

    return true;
}

} // namespace sala::sym::mem::ops
