#include "expr/context.hpp"

#include <limits>


namespace sala::sym::expr
{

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
