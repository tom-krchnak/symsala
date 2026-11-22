#include "expr/context.hpp"
#include "smt_be/provider.hpp"

#include <array>
#include <vector>

#include <limits>


namespace sala::sym::expr
{

Expr Context::bool_val( bool value )
{
    return Expr( this, backend().boolean( value ) );
}

Expr Context::bv_val( u64 value, u32 width )
{
    ASSERT( width != 0 );
    return Expr( this, backend().numeral_u64( value, width ) );
}

Expr Context::make( Op op, view< Expr > args, u64 p0, u64 p1 )
{
    std::vector< smt::ExprHandle > handles;
    handles.reserve( args.size() );

    for ( const auto &arg : args )
    {
        ASSERT( arg.valid() );
        ASSERT( &arg.ctx() == this );

        handles.push_back( arg._handle );
    }

    return Expr( this, backend().make( op, handles, p0, p1 ) );
}

Expr Context::fresh( std::string_view prefix, Sort sort )
{
    ASSERT( &sort.ctx() == this );
    return Expr( this, backend().symbol( prefix, sort, true ) );
}

Expr Context::make( Op op, const Expr &arg, u64 p0, u64 p1 )
{
    return make( op, view< Expr >( &arg, 1 ), p0, p1 );
}

Expr Context::make( Op op, const Expr &a, const Expr &b, u64 p0, u64 p1 )
{
    const std::array args{ a, b };
    return make( op, view< Expr >( args ), p0, p1 );
}

Expr Context::make( Op op, const Expr &a, const Expr &b, const Expr &c )
{
    const std::array args{ a, b, c };
    return make( op, view< Expr >( args ) );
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

Sort Context::array_sort( Sort index, Sort element )
{
    ASSERT( &index.ctx() == this );
    ASSERT( &element.ctx() == this );

    ASSERT( index.kind() == Kind::BV );
    ASSERT( element.kind() == Kind::Bool && element.kind() == Kind::BV );

    return Sort( this, Kind::Array, element.width(),
        0, index.width(), element.kind() );
}

} // namespace sala::sym::expr
