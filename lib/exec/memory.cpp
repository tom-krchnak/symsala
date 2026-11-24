#include "exec/memory.hpp"
#include "expr/context.hpp"

#include <limits>

namespace sala::sym::exec
{

MemoryAccess::MemoryAccess( const Program &program, const ExecConfig &config,
    Expr::Context &context )
    : _memory( make_memory( program, config, context ) )
{}

static mem::AccessSpec access_spec( u64 bytes, mem::AccessKind kind )
{
    if ( bytes == 0 || bytes > std::numeric_limits< u64 >::max() / 8 )
        throw UNSUPPORTED( "invalid memory access size: ", bytes );

    return mem::AccessSpec{ .value_bits = 8 * bytes, .byte_extent = bytes, .kind = kind };
}

template< typename T >
static T apply( State &state, mem::Memory::Step< T > step )
{
    using Success = mem::Success< mem::State, T >;
    using Outcome = mem::Memory::Step< T >::Outcome;

    Outcome *selected = nullptr;

    for ( u64 i = 0; i < step.size(); ++i )
    {
        auto &outcome = step[ i ];
        if ( outcome.guard.is_false() )
            continue;

        if ( !outcome.guard.is_true() || selected )
            throw UNSUPPORTED( "guarded memory outcomes require execution path splitting" );

        selected = &outcome;
    }

    if ( step.precision.kind != mem::Precision::Exact )
        throw UNSUPPORTED( "non-exact memory outcomes" );

    if ( !selected )
    {
        throw MemoryFailure( step.first.guard.ctx().bool_val( true ),
            mem::SolverFailure( "memory outcomes did not cover the current path" ) );
    }

    if ( const auto *fault = std::get_if< mem::Fault >( &selected->result ) )
        throw MemoryFailure( selected->guard, *fault );

    if ( const auto *incomplete = std::get_if< mem::Incomplete >( &selected->result ) )
        throw MemoryFailure( selected->guard, *incomplete );

    auto *success = std::get_if< Success >( &selected->result );
    ASSERT( success, "invalid memory outcome" );

    state.mem = std::move( success->state );
    return std::move( success->value );
}

Expr MemoryAccess::allocate( State &state, const mem::AllocRequest &request )
{
    auto memory = _memory->fork( state.mem );
    return apply( state, _memory->allocate( std::move( memory ), request ) ).base;
}

void MemoryAccess::deallocate( State &state, const Expr &address )
{
    auto memory = _memory->fork( state.mem );
    apply( state, _memory->deallocate( std::move( memory ), address ) );
}

Expr MemoryAccess::reallocate( State &state, const Expr &address, const Expr &extent )
{
    auto memory = _memory->fork( state.mem );
    return apply( state, _memory->reallocate( std::move( memory ), address, extent ) );
}

void MemoryAccess::retire_scope( State &state, mem::ScopeId scope )
{
    auto memory = _memory->fork( state.mem );
    state.mem = _memory->retire_scope( std::move( memory ), scope );
}

void MemoryAccess::retire_frame( State &state )
{
    ASSERT( !state.frames.empty(), "cannot retire memory without a frame" );

    auto memory = _memory->fork( state.mem );
    const auto &frame = state.frame();

    ASSERT( frame.scope != 0, "frame has no assigned stack scope" );

    for ( const auto scope : frame.dynamic_scopes )
        memory = _memory->retire_scope( std::move( memory ), scope );

    state.mem = _memory->retire_scope( std::move( memory ), frame.scope );
}

Expr MemoryAccess::load( State &state, const Expr &address, u64 bytes )
{
    mem::LoadSpec spec
    {
        .access = access_spec( bytes, mem::AccessKind::Read ),
        .enable = ctx().bool_val( true )
    };

    auto memory = _memory->fork( state.mem );
    return apply( state, _memory->load( std::move( memory ), address, spec ) );
}

void MemoryAccess::store( State &state, const Expr &address, u64 bytes, const Expr &value )
{
    mem::StoreSpec spec
    {
        .access = access_spec( bytes, mem::AccessKind::Write ),
        .enable = ctx().bool_val( true )
    };

    auto memory = _memory->fork( state.mem );
    apply( state, _memory->store( std::move( memory ), address, value, spec ) );
}

void MemoryAccess::copy( State &state, const Expr &dst, const Expr &src,
    const Expr &extent, mem::OverlapPolicy overlap )
{
    auto memory = _memory->fork( state.mem );
    apply( state, _memory->copy( std::move( memory ), dst, src, extent, overlap ) );
}

void MemoryAccess::fill( State &state, const Expr &dst,
    const Expr &value, const Expr &extent )
{
    auto memory = _memory->fork( state.mem );
    apply( state, _memory->fill( std::move( memory ), dst, value, extent ) );
}

void MemoryAccess::symbolize( State &state, const Expr &dst, const Expr &extent )
{
    auto memory = _memory->fork( state.mem );
    apply( state, _memory->symbolize( std::move( memory ), dst, extent ) );
}

} // namespace sala::sym::exec
