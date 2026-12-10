#include "expr/expr.hpp"
#include "expr/context.hpp"
#include "smt_be/provider.hpp"


namespace sala::sym
{

Expr::Expr( Context *owner, smt::ExprHandle handle )
    : _owner( owner )
    , _handle( handle )
{
    ASSERT( owner != nullptr );
    ASSERT( handle != 0 );
}

Expr::Expr( const Expr &other )
    : _owner( other._owner )
    , _handle( other._handle )
{
    if ( _owner )
        _owner->backend().retain( _handle );
}

Expr::Expr( Expr &&other ) noexcept
    : _owner( std::exchange( other._owner, nullptr ) )
    , _handle( std::exchange( other._handle, 0 ) )
{}

Expr &Expr::operator=( const Expr &other )
{
    if ( this != &other )
    {
        Expr copy( other );
        *this = std::move( copy );
    }

    return *this;
}

Expr &Expr::operator=( Expr &&other ) noexcept
{
    if ( this != &other )
    {
        if ( _owner )
            _owner->backend().release( _handle );

        _owner = std::exchange( other._owner, nullptr );
        _handle = std::exchange( other._handle, 0 );
    }

    return *this;
}

Expr::~Expr()
{
    if ( _owner != nullptr )
        _owner->backend().release( _handle );
}

Expr::Context &Expr::ctx() const
{
    ASSERT( valid(), "invalid expression has no context" );
    return *_owner;
}

Expr::Sort Expr::sort() const
{
    return ctx().backend().sort( ctx(), _handle );
}

Expr::Op Expr::op() const
{
    return ctx().backend().op( _handle );
}

u32 Expr::child_count() const
{
    return ctx().backend().child_count( _handle );
}

Expr Expr::child( u32 index ) const
{
    return Expr( _owner, ctx().backend().child( _handle, index ) );
}

u32 Expr::parameter( u32 index ) const
{
    return ctx().backend().param( _handle, index );
}

opt< u64 > Expr::numeral_u64() const
{
    return ctx().backend().numeral_u64( _handle );
}

Expr Expr::simplify( u32 max_steps ) const
{
    const auto kind = op();
    const bool is_literal = kind == Op::Numeral
        || kind == Op::True || kind == Op::False;

    if ( is_literal )
        return *this;

    return Expr( _owner, ctx().backend().simplify( _handle, max_steps ) );
}

std::string Expr::numeral_string() const
{
    return ctx().backend().numeral_string( _handle );
}

std::string Expr::str() const
{
    return ctx().backend().display( _handle );
}

Expr Expr::extract( u32 high, u32 low ) const
{
    ASSERT( is_bv(), "extraction requires a bitvector" );
    ASSERT( low <= high && high < width(), "invalid extraction range" );

    if ( low == 0 && high == width() - 1 )
        return *this;

    if ( op() == Op::Extract )
    {
        const auto offset = parameter( 1 );
        return ctx().make( Op::Extract, child( 0 ), high + offset, low + offset );
    }

    return ctx().make( Op::Extract, *this, high, low );
}

bool Expr::identical( const Expr &other ) const
{
    if ( _owner != other._owner )
        return false;

    if ( !_owner )
        return true;

    return ctx().backend().identical( _handle, other._handle );
}

u64 Expr::identity_hash() const
{
    return ctx().backend().hash( _handle );
}

} // namespace sala::sym
