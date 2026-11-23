#include "exec/memory.hpp"
#include "expr/context.hpp"

#include <limits>

namespace sala::sym::exec
{

MemoryAccess::MemoryAccess( const Program &program, const ExecConfig &config,
    Expr::Context &context )
    : _memory( make_memory( program, config, context ) )
{}

static AccessSpec access_spec( u64 bytes, AccessKind kind )
{
    if ( bytes == 0 || bytes > std::numeric_limits< u64 >::max() / 8 )
        throw UNSUPPORTED( "invalid memory access size: ", bytes );

    return AccessSpec{ .value_bits = 8 * bytes, .byte_extent = bytes, .kind = kind };
}

template< typename T >
static T apply( State &state, Memory::Step< T > step )
{
    using Success = mem::Success< Memory::State, T >;
    using Outcome = Memory::Step< T >::Outcome;

    Outcome *selected = nullptr;

    for ( u64 i = 0; i < step.size(); ++i )
    {
        auto &outcome = step[ i ];
        if ( outcome.guard.is_false() )
            continue;

        ASSERT( outcome.guard.is_true() && !selected,
            "guarded memory outcomes require execution path splitting" );

        selected = &outcome;
    }

    ASSERT( selected && step.precision.kind == mem::Precision::Exact,
        "memory operation has no unconditional exact outcome" );

    auto *success = std::get_if< Success >( &selected->result );
    ASSERT( success, "memory operation did not succeed" );

    state.mem = std::move( success->state );
    return std::move( success->value );
}

Expr MemoryAccess::allocate( State &state, const AllocRequest &request )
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
    Memory::LoadSpec spec
    {
        .access = access_spec( bytes, AccessKind::Read ),
        .enable = ctx().bool_val( true )
    };

    auto memory = _memory->fork( state.mem );
    return apply( state, _memory->load( std::move( memory ), address, spec ) );
}

void MemoryAccess::store( State &state, const Expr &address, u64 bytes, const Expr &value )
{
    StoreSpec spec
    {
        .access = access_spec( bytes, AccessKind::Write ),
        .enable = ctx().bool_val( true )
    };

    auto memory = _memory->fork( state.mem );
    apply( state, _memory->store( std::move( memory ), address, value, spec ) );
}

void MemoryAccess::copy( State &state, const Expr &dst, const Expr &src,
    const Expr &extent, OverlapPolicy overlap )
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
