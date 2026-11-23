#include "smt/model.hpp"

#include "core/error.hpp"
#include "smt/error.hpp"
#include "smt_be/model.hpp"

#include <utility>


namespace sala::sym::smt
{


Model::Model( Expr::Context *ctx, ptr< backend::Model > impl )
    : _ctx( ctx )
    , _impl( std::move( impl ) )
{}

Model::~Model() = default;

Model::Model( Model && ) noexcept = default;
Model &Model::operator=( Model && ) noexcept = default;

Expr Model::eval( const Expr &expr, bool completion ) const
{
    ASSERT( _impl != nullptr );
    ASSERT( &expr.ctx() == _ctx );

    return Expr( _ctx, _impl->eval( expr._handle, completion ) );
}

bool Model::eval_bool( const Expr &expr ) const
{
    Expr value = eval( expr );
    if ( !value.is_bool() || ( !value.is_true() && !value.is_false() ) )
        throw BackendFailure( "model did not return a Boolean literal" );

    return value.is_true();
}

std::string Model::eval_bv( const Expr &expr ) const
{
    Expr value = eval( expr );
    if ( !value.is_bv() || !value.is_numeral() )
        throw BackendFailure( "model did not return an exact BV numeral" );

    return value.numeral_string();
}

} // namespace sala::sym::smt








