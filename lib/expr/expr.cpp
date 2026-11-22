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

Expr::~Expr()
{
    if ( _owner != nullptr )
        _owner->backend().release( _handle );
}

Expr::Context &Expr::ctx() const
{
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

std::string Expr::numeral_string() const
{
    return ctx().backend().numeral_string( _handle );
}


} // namespace sala::sym
