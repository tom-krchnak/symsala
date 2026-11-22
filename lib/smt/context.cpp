#include "smt/context.hpp"


namespace sala::sym::smt
{

static ptr< backend::Provider > select_provider( ProviderKind kind )
{
    ASSERT( kind == ProviderKind::Z3 );
    return make_z3();
}

Context::Context( ProviderKind kind )
    : _provider( select_provider( kind ) )
    , _terms( *_provider )
    , _solvers( *_provider, _terms )
{}

Context::~Context() = default;

} // namespace sala::sym::smt
