#include "mem/object_range.hpp"
#include "expr/context.hpp"
#include "mem/alloc/allocator.hpp"
#include "mem/ops/address_bounds.hpp"
#include "utils/iter.hpp"

#include <algorithm>
#include <limits>

namespace sala::sym::mem
{
namespace
{

using Op = Expr::Op;

struct Comparison
{
    Expr left, right;
    bool is_signed, strict;

    static opt< Comparison > from( const Expr &fact )
    {
        const bool negated = fact.op() == Op::Not;
        const auto term = negated ? fact.child( 0 ) : fact;
        const auto op = term.op();
        const bool is_signed = op == Op::Slt || op == Op::Sle
            || op == Op::Sgt || op == Op::Sge;
        const bool is_unsigned = op == Op::Ult || op == Op::Ule
            || op == Op::Ugt || op == Op::Uge;
        if ( !is_signed && !is_unsigned )
            return {};

        const bool greater = op == Op::Sgt || op == Op::Sge
            || op == Op::Ugt || op == Op::Uge;
        const bool strict = op == Op::Slt || op == Op::Sgt
            || op == Op::Ult || op == Op::Ugt;
        const bool reverse = greater != negated;

        return Comparison{ term.child( reverse ? 1 : 0 ),
            term.child( reverse ? 0 : 1 ), is_signed, strict != negated };
    }
};

struct UpperBound
{
    const Expr &index;
    u64 maximum;
    bool nonnegative = false;
    opt< u64 > unsigned_bound, signed_bound;
    u32 remaining = 32;

    void inspect( const Expr &fact )
    {
        --remaining;
        if ( fact.op() == Op::And )
        {
            for ( u32 j = 0; remaining && j < fact.child_count(); ++j )
                inspect( fact.child( j ) );
            return;
        }

        const auto rel = Comparison::from( fact );
        if ( !rel )
            return;

        if ( rel->is_signed && rel->right.identical( index ) )
        {
            const auto low = rel->left.numeral_u64();
            nonnegative |= low && ( *low <= maximum / 2
                || ( *low == maximum && rel->strict ) );
        }
        if ( !rel->left.identical( index ) )
            return;

        const auto high = rel->right.numeral_u64();
        const bool unusable = !high || ( rel->is_signed && *high > maximum / 2 )
            || ( rel->strict && *high == 0 );
        if ( unusable )
            return;

        const auto limit = *high - ( rel->strict ? 1 : 0 );
        auto &bound = rel->is_signed ? signed_bound : unsigned_bound;
        if ( !bound || limit < *bound )
            bound = limit;
    }

    static opt< u64 > on_path( const Expr &index, view< Expr > path )
    {
        constexpr auto u64_max = std::numeric_limits< u64 >::max();
        UpperBound scan{ index, u64_max >> ( 64 - index.width() ) };

        for ( const auto &fact : util::reversed( path ) )
        {
            if ( !scan.remaining )
                break;

            ASSERT( fact.valid() && fact.is_bool() && &fact.ctx() == &index.ctx() );
            scan.inspect( fact );
        }

        const bool use_signed = scan.nonnegative && scan.signed_bound
            && ( !scan.unsigned_bound || *scan.signed_bound < *scan.unsigned_bound );
        return use_signed ? scan.signed_bound : scan.unsigned_bound;
    }
};

opt< ops::AddressBounds > indexed_bounds( const Expr &start, view< Expr > path )
{
    constexpr auto u64_max = std::numeric_limits< u64 >::max();

    if ( path.empty() || start.op() != Op::Add || start.child_count() != 2 )
        return {};

    auto base = start.child( 0 );
    auto index = start.child( 1 );
    if ( !base.is_numeral() )
        std::swap( base, index );

    const auto first = base.numeral_u64();
    if ( !first )
        return {};

    u64 stride = 1;
    if ( index.op() == Op::Mul && index.child_count() == 2 )
    {
        auto scale = index.child( 0 );
        auto factor = index.child( 1 );
        if ( !scale.is_numeral() )
            std::swap( scale, factor );

        stride = scale.numeral_u64().value_or( 0 );
        if ( !stride )
            return {};

        index = std::move( factor );
    }

    const auto high = UpperBound::on_path( index, path );
    const auto maximum = u64_max >> ( 64 - start.width() );
    if ( !high || *high > ( maximum - *first ) / stride )
        return {};

    return ops::AddressBounds{ *first, *first + stride * *high };
}

} // namespace

Expr ObjectRange::offset( u64 lane ) const
{
    ASSERT( lane < _extent );

    if ( lane == 0 )
        return _offset;

    return ( _offset + _offset.ctx().bv_val( lane, _offset.width() ) ).simplify();
}

opt< ObjectRange > ObjectRange::find( const Allocator &allocator, const Expr &pointer,
    u64 extent, AccessKind kind, view< Expr > path )
{
    if ( !allocator.is_concrete() || !extent || !pointer.is_bv() || pointer.width() > 64 )
        return {};

    const auto start = pointer.simplify();
    const auto contained = [ & ]( ops::AddressBounds bounds ) -> opt< ObjectRange >
    {
        const auto object = allocator.find( bounds.low );
        if ( !object || !object->live )
            return {};

        const auto last_offset = bounds.high - object->base;
        const bool permitted = kind == AccessKind::Read
            ? object->permissions.read
            : object->permissions.write;
        const bool fits = last_offset < object->size
            && extent <= object->size - last_offset;
        if ( !permitted || !fits )
            return {};

        const auto base = start.ctx().bv_val( object->base, start.width() );
        return ObjectRange( object->base, object->size, ( start - base ).simplify(), extent );
    };

    if ( auto region = contained( ops::address_bounds( start ) ) )
        return region;

    if ( const auto bounds = indexed_bounds( start, path ) )
        return contained( *bounds );

    return {};
}

} // namespace sala::sym::mem
