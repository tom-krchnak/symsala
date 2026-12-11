#include "smt_be/provider.hpp"
#include "smt/error.hpp"
#include "smt/model.hpp"
#include "smt/solver.hpp"

#include <exception>
#include <utility>
#include <vector>


namespace sala::sym::smt
{

Solver::Solver( Expr::Context &ctx, ptr< backend::Solver > impl )
    : _ctx( &ctx )
    , _impl( std::move( impl ) )
{
    ASSERT( _impl != nullptr, "backend did not create a solver" );
}

Solver::~Solver()
{
    try
    {
        finish_check();
    }
    catch ( ... )
    {}
}

Solver::Solver( Solver &&other ) noexcept
    : _ctx( std::exchange( other._ctx, nullptr ) )
    , _impl( std::move( other._impl ) )
    , _prepared( std::exchange( other._prepared, false ) )
{}

Solver &Solver::operator=( Solver &&other ) noexcept
{
    if ( this != &other )
    {
        try
        {
            finish_check();
        }
        catch ( ... )
        {}

        _impl = std::move( other._impl );
        _ctx = std::exchange( other._ctx, nullptr );
        _prepared = std::exchange( other._prepared, false );
    }

    return *this;
}

void Solver::reset()
{
    std::exception_ptr failure;
    try
    {
        finish_check();
    }
    catch ( ... )
    {
        failure = std::current_exception();
    }

    try
    {
        _impl->reset();
    }
    catch ( ... )
    {
        if ( !failure )
            throw;
    }

    if ( failure )
        std::rethrow_exception( failure );
}

void Solver::add( const Expr &assertion )
{
    ASSERT( &assertion.ctx() == _ctx );
    ASSERT( assertion.is_bool() );

    _impl->add( assertion._handle );
}

void Solver::prepare_model_terms( view< Expr > terms )
{
    std::vector< ExprHandle > handles;
    handles.reserve( terms.size() );

    for ( const auto &term : terms )
    {
        ASSERT( &term.ctx() == _ctx );
        handles.push_back( term._handle );
    }

    _impl->prepare_model_terms( handles );
}
void Solver::prepare_check()
{
    if ( _prepared )
        return;

    _prepared = true;

    try
    {
        _impl->prepare_check();
    }
    catch ( ... )
    {
        try
        {
            finish_check();
        }
        catch ( ... )
        {}

        throw;
    }
}

void Solver::finish_check()
{
    if ( !_prepared )
        return;

    _prepared = false;
    _impl->finish_check();
}

SolverStatus Solver::check()
{
    return check_impl( {} );
}

SolverStatus Solver::check_impl( opt< ExprHandle > assumption )
{
    const auto check = [ & ]
    {
        return assumption
            ? _impl->check_assuming( *assumption )
            : _impl->check();
    };

    if ( _prepared )
        return check();

    prepare_check();

    try
    {
        const auto status = check();
        finish_check();

        return status;
    }
    catch ( ... )
    {
        try
        {
            finish_check();
        }
        catch ( ... )
        {}

        throw;
    }
}

bool Solver::supports_assumptions() const
{
    return _impl->supports_assumptions();
}

SolverStatus Solver::check_assuming( const Expr &condition )
{
    ASSERT( _ctx == &condition.ctx() && condition.is_bool() );
    ASSERT( supports_assumptions() );
    return check_impl( condition._handle );
}

std::string Solver::reason_unknown() const
{
    return _impl->reason_unknown();
}

Model Solver::model() const
{
    return Model( _ctx, _impl->model() );
}


SolverFactory::SolverFactory( backend::Provider &provider, Expr::Context &terms ) noexcept
    : _provider( provider )
    , _terms( &terms )
{}

Solver SolverFactory::create() const
{
    return Solver( *_terms, _provider.solver() );
}

} // namespace sala::sym::smt
