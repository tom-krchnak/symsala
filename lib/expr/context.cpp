#include "expr/context.hpp"
#include "smt_be/provider.hpp"
#include "smt/error.hpp"

#include <array>
#include <vector>

#include <limits>


namespace sala::sym::expr
{

Context::Context( smt::backend::Provider &backend )
    : _backend( &backend )
    , TRUE( this, backend.boolean( true ) )
    , FALSE( this, backend.boolean( false ) )
{}

Expr Context::bool_val( bool value )
{
    return value ? TRUE : FALSE;
}

Expr Context::bv_val( u64 value, u32 width )
{
    ASSERT( width != 0 );
    return Expr( this, backend().numeral_u64( value, width ) );
}

Expr Context::bv_val( const char *decimal, unsigned width )
{
    ASSERT( decimal, "decimal text must not be null" );
    ASSERT( width != 0 );
    return Expr( this, backend().numeral( decimal, width ) );
}

Expr Context::bv_zero( u32 width )
{
    return bv_val( u64( 0 ), width );
}

Expr Context::bv_one( u32 width )
{
    return bv_val( 1, width );
}

Expr Context::bv_ones( u32 width )
{
    return make( Op::BVNot, bv_zero( width ) ).simplify();
}

smt::ExprHandle Context::operand( const Expr &arg ) const
{
    ASSERT( arg.valid() );
    ASSERT( &arg.ctx() == this );
    return arg._handle;
}

Expr Context::make( Op op, view< Expr > args, u64 p0, u64 p1 )
{
    std::array< smt::ExprHandle, 3 > small;
    if ( args.size() <= small.size() )
    {
        for ( u64 i = 0; i < args.size(); ++i )
            small[ i ] = operand( args[ i ] );

        return Expr( this, backend().make( op,
            view< smt::ExprHandle >( small.data(), args.size() ), p0, p1 ) );
    }

    std::vector< smt::ExprHandle > handles;
    handles.reserve( args.size() );
    for ( const auto &arg : args )
        handles.push_back( operand( arg ) );

    return Expr( this, backend().make( op, handles, p0, p1 ) );
}

Expr Context::named( const char *name, Sort sort )
{
    ASSERT( name, "symbol name must not be null" );
    ASSERT( &sort.ctx() == this );
    return Expr( this, backend().symbol( name, sort, false ) );
}

Expr Context::fresh( const char *prefix, Sort sort )
{
    ASSERT( prefix, "symbol prefix must not be null" );
    ASSERT( &sort.ctx() == this );
    return Expr( this, backend().symbol( prefix, sort, true ) );
}

Expr Context::make( Op op, const Expr &arg, u64 p0, u64 p1 )
{
    const std::array handles{ operand( arg ) };
    return Expr( this, backend().make( op, handles, p0, p1 ) );
}

Expr Context::make( Op op, const Expr &a, const Expr &b, u64 p0, u64 p1 )
{
    const std::array handles{ operand( a ), operand( b ) };
    return Expr( this, backend().make( op, handles, p0, p1 ) );
}

Expr Context::make( Op op, const Expr &a, const Expr &b, const Expr &c )
{
    const std::array handles{ operand( a ), operand( b ), operand( c ) };
    return Expr( this, backend().make( op, handles, 0, 0 ) );
}

Sort Context::bool_sort() noexcept
{
    return Sort( this, Kind::Bool );
}

Sort Context::bv_sort( u32 width )
{
    ASSERT( width != 0 );
    return Sort( this, Kind::BV, width );
}

Sort Context::fp_sort( u32 exponent, u32 significand )
{
    ASSERT( exponent >= 2 );
    ASSERT( significand >= 2 );
    ASSERT( exponent <= std::numeric_limits< u32 >::max() - significand );

    return Sort( this, Kind::Float, exponent + significand, exponent );
}

Sort Context::rounding_sort() noexcept
{
    return Sort( this, Kind::RoundingMode );
}

Expr Context::rne()
{
    return Expr( this, backend().rounding( true ) );
}

Expr Context::rtz()
{
    return Expr( this, backend().rounding( false ) );
}

Sort Context::array_sort( Sort index, Sort element )
{
    ASSERT( &index.ctx() == this );
    ASSERT( &element.ctx() == this );

    ASSERT( index.kind() == Kind::BV );
    ASSERT( element.kind() == Kind::Bool || element.kind() == Kind::BV );

    const auto width = element.kind() == Kind::BV ? element.width() : 0;
    return Sort( this, Kind::Array, width,
        0, index.width(), element.kind() );
}

Expr Context::const_array( Sort index, const Expr &value )
{
    ASSERT( &index.ctx() == this && index.kind() == Kind::BV );
    ASSERT( value.valid() && &value.ctx() == this );
    ASSERT( value.is_bool() || value.is_bv() );

    return Expr( this, backend().const_array( index, value._handle ) );
}

Expr Context::array_select( const Expr &array, const Expr &index )
{
    ASSERT( array.valid() && &array.ctx() == this && array.is_array() );
    ASSERT( index.valid() && &index.ctx() == this && index.is_bv() );
    ASSERT( index.width() == array.sort().index_width() );

    return make( Op::Select, array, index );
}

Expr Context::simplify_select( const Expr &array, const Expr &index )
{
    ASSERT( array.valid() && &array.ctx() == this && array.is_array() );
    ASSERT( index.valid() && &index.ctx() == this && index.is_bv() );
    ASSERT( index.width() == array.sort().index_width() );

    return Expr( this, backend().simplify_select( array._handle, index._handle ) );
}

Expr Context::array_store( const Expr &array, const Expr &index, const Expr &value )
{
    ASSERT( array.valid() && &array.ctx() == this && array.is_array() );
    ASSERT( index.valid() && &index.ctx() == this && index.is_bv() );
    ASSERT( index.width() == array.sort().index_width() );
    ASSERT( value.valid() && &value.ctx() == this );
    ASSERT( value.sort().kind() == array.sort().elem_kind() );
    ASSERT( !value.is_bv() || value.width() == array.sort().elem_width() );

    return make( Op::Store, array, index, value );
}

Expr Context::range_fill( const Expr &array, const Expr &start,
    const Expr &length, const Expr &value, opt< u64 > finite_bound )
{
    ASSERT( array.valid() && &array.ctx() == this && array.is_array() );
    ASSERT( start.valid() && &start.ctx() == this && start.is_bv() );
    ASSERT( start.width() == array.sort().index_width() );
    ASSERT( length.valid() && &length.ctx() == this && length.is_bv() );
    ASSERT( value.valid() && &value.ctx() == this );
    ASSERT( value.sort().kind() == array.sort().elem_kind() );
    ASSERT( !value.is_bv() || value.width() == array.sort().elem_width() );

    return Expr( this, backend().range_fill( array._handle, start._handle,
        length._handle, value._handle, finite_bound ) );
}

Expr Context::range_copy( const Expr &dest, const Expr &source, const Expr &length,
    const Expr &dst_start, const Expr &src_start, opt< u64 > finite_bound )
{
    ASSERT( dest.valid() && &dest.ctx() == this && dest.is_array() );
    ASSERT( source.valid() && &source.ctx() == this && source.sort() == dest.sort() );
    ASSERT( dst_start.valid() && &dst_start.ctx() == this && dst_start.is_bv() );
    ASSERT( src_start.valid() && &src_start.ctx() == this && src_start.is_bv() );
    ASSERT( dst_start.width() == dest.sort().index_width() );
    ASSERT( src_start.width() == dest.sort().index_width() );
    ASSERT( length.valid() && &length.ctx() == this && length.is_bv() );

    return Expr( this, backend().range_copy( dest._handle, source._handle,
        length._handle, dst_start._handle, src_start._handle, finite_bound ) );
}

Expr Context::substitute( const Expr &term, view< Expr > from, view< Expr > to )
{
    ASSERT( term.valid() && &term.ctx() == this );
    ASSERT( from.size() == to.size() );
    ASSERT( from.size() <= std::numeric_limits< u32 >::max() );

    std::vector< smt::ExprHandle > sources, replacements;
    for ( u64 i = 0; i < from.size(); ++i )
    {
        ASSERT( from[ i ].valid() && &from[ i ].ctx() == this );
        ASSERT( to[ i ].valid() && &to[ i ].ctx() == this );
        ASSERT( from[ i ].sort() == to[ i ].sort() );

        sources.push_back( from[ i ]._handle );
        replacements.push_back( to[ i ]._handle );
    }

    return Expr( this, backend().substitute( term._handle,
        sources, replacements ) );
}

Expr Context::fp_canonical_bits( const Expr &floating )
{
    ASSERT( floating.valid() && &floating.ctx() == this && floating.is_fp() );
    const auto sort = floating.sort();
    const auto width = sort.width();
    const bool binary32 = sort.exponent_width() == 8
        && sort.significand_width() == 24;
    const bool binary64 = sort.exponent_width() == 11
        && sort.significand_width() == 53;

    if ( !binary32 && !binary64 )
        throw smt::Unsupported( "canonical FP bits support 32/64-bit formats" );

    const auto canonical = bv_val( width == 32 ? 0x7fc00000ULL : 0x7ff8000000000000ULL, width );
    return make( Op::Ite, make( Op::FpIsNaN, floating ), canonical,
        make( Op::FpToBits, floating ) );
}

} // namespace sala::sym::expr
