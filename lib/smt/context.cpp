#include "smt/context.hpp"


namespace sala::sym::smt
{

static ptr< backend::Provider > select_provider( ProviderKind kind )
{
    ASSERT( kind == ProviderKind::Z3 );
    return make_z3();
}

static ptr< backend::Provider > require_provider( ptr< backend::Provider > provider )
{
    ASSERT( provider != nullptr, "SMT context requires a provider" );
    return provider;
}

Context::Context( ProviderKind kind )
    : Context( select_provider( kind ) )
{}

Context::Context( ptr< backend::Provider > provider )
    : _provider( require_provider( std::move( provider ) ) )
    , _terms( *_provider )
    , _solvers( *_provider, _terms )
{}

Context::~Context() = default;

} // namespace sala::sym::smt
