#include "exec/mem/memory.hpp"
#include "core/config.hpp"
#include "exec/mem/transition.hpp"
#include "exec/query/queries.hpp"
#include "expr/context.hpp"
#include "smt/error.hpp"

#include <limits>

namespace sala::sym::exec
{

QueryResult< bool > MemoryAccess::prove_on_path( const State &state,
    const Expr &condition )
{
    if ( !state.path_cond.known_feasible() )
        return false;

    return _queries.must_be_true( condition, state.path_cond.constraints() );
}

MemoryAccess::MemoryAccess( const ExecConfig &config,
        Expr::Context &context, StateManager &states, Queries &queries )
    : _config( config )
    , _memory( make_ptr< mem::Memory >( context, config.layout ) )
    , _states( states )
    , _queries( queries )
{
    ASSERT( &queries.expr_ctx() == &context,
        "memory and queries must share a context" );
}

template< typename T >
MemoryOutcomes< T > MemoryAccess::select(
    State &state, mem::Memory::Step< T > step )
{
    ASSERT( state.mem.has_storage(),
        "memory consumption needs the pre-operation state" );

    MemoryTransitions transitions( _states, _queries );
    return transitions.apply( state, std::move( step ) );
}

static mem::AccessSpec access_spec( u64 bytes, mem::AccessKind kind )
{
    if ( bytes == 0 || bytes > std::numeric_limits< u64 >::max() / 8 )
        throw UNSUPPORTED( "invalid memory access size: ", bytes );

    return mem::AccessSpec
    {
        .value_bits = 8 * bytes,
        .byte_extent = bytes,
        .kind = kind
    };
}

mem::LoadSpec MemoryAccess::load_spec( u64 bytes ) const
{
    return mem::LoadSpec
    {
        .access = access_spec( bytes, mem::AccessKind::Read ),
        .enable = ctx().bool_val( true )
    };
}

mem::StoreSpec MemoryAccess::store_spec( u64 bytes ) const
{
    return
    {
        .access = access_spec( bytes, mem::AccessKind::Write ),
        .enable = ctx().bool_val( true )
    };
}

static view< Expr > access_constraints( const State &state, const Expr &address )
{
    return address.valid() && address.is_numeral()
        ? view< Expr >{}
        : state.path_cond.constraints();
}

MemoryOutcomes< Expr > MemoryAccess::load(
    State &state, const Expr &address, u64 bytes )
{
    return load( state, address, load_spec( bytes ) );
}

MemoryOutcomes< Expr > MemoryAccess::load( State &state,
    const Expr &address, const mem::LoadSpec &spec )
{
    if ( state.status() == State::Status::Running && state.path_cond.known_feasible() )
    {
        if ( auto value = _memory->try_load_native( state.mem, address, spec ) )
        {
            (void) _queries.may_be_true_on_path( ctx().TRUE, state.path_cond );
            MemoryOutcomes< Expr > outcomes;
            outcomes.push_back( { &state, ctx().TRUE, std::move( *value ) } );
            return outcomes;
        }
    }

    auto step = _memory->load( fork( state.mem ), address, spec,
        access_constraints( state, address ) );
    return select( state, std::move( step ) );
}

MemoryOutcomes< Unit > MemoryAccess::store( State &state,
    const Expr &address, u64 bytes, const Expr &value )
{
    return store( state, address, value, store_spec( bytes ) );
}

opt< Expr > MemoryAccess::probe_load( const State &state,
    const Expr &address, u64 bytes )
{
    auto step = _memory->load( fork( state.mem ), address,
        load_spec( bytes ), access_constraints( state, address ) );
    const bool unconditional = step.size() == 1
        && step[ 0 ].is_success() && step[ 0 ].guard.is_true();

    if ( !unconditional )
        return {};

    return step[ 0 ].value();
}

opt< mem::State > MemoryAccess::probe_store( const State &state,
    const Expr &address, u64 bytes, const Expr &value )
{
    auto step = _memory->store( fork( state.mem ), address,
        value, store_spec( bytes ), access_constraints( state, address ) );
    const bool unconditional = step.size() == 1
        && step[ 0 ].is_success() && step[ 0 ].guard.is_true();

    if ( !unconditional )
        return {};

    return std::move( step[ 0 ].state() );
}

Expr MemoryAccess::store_address( const State &state, const Expr &address,
    const Expr &value, const mem::StoreSpec &spec )
{
    const bool skip_probe = state.status() != State::Status::Running
        || state.path_cond.empty()
        || !address.valid() || &address.ctx() != &ctx() || !address.is_bv()
        || address.width() != layout().ptr_bits || address.is_numeral()
        || !value.valid() || &value.ctx() != &ctx() || !value.is_bv()
        || ( spec.access.value_bits && value.width() != spec.access.value_bits )
        || !spec.enable.valid()
        || &spec.enable.ctx() != &ctx() || !spec.enable.is_bool();

    if ( skip_probe )
        return address;

    try
    {
        if ( spec.enable.simplify().is_false() )
            return address;

        const auto simplified = address.simplify();
        if ( simplified.is_numeral() )
            return simplified;

        const auto path = state.path_cond.constraints();
        const auto candidate = _queries.get_value( simplified, path );
        if ( !candidate.has_value() )
            return address;

        const auto &sample = candidate.value();
        if ( !sample.valid() || &sample.ctx() != &ctx() || !sample.is_bv()
            || sample.width() != layout().ptr_bits || !sample.is_numeral() )
            return address;

        const auto unique = _queries.must_be_true( simplified == sample, path );
        if ( unique.has_value() && unique.value() )
            return sample;
    }
    catch ( const smt::Unsupported & )
    {}
    catch ( const smt::BackendFailure & )
    {}

    return address;
}

MemoryOutcomes< Unit > MemoryAccess::store( State &state,
    const Expr &address, const Expr &value, const mem::StoreSpec &spec )
{
    const auto destination = store_address( state, address, value, spec );
    auto step = _memory->store( fork( state.mem ), destination, value, spec,
        access_constraints( state, destination ) );

    return select( state, std::move( step ) );
}

MemoryOutcomes< Unit > MemoryAccess::initialize_bytes(
    State &state, const Expr &address, view< u8 > bytes )
{
    auto step = _memory->initialize_bytes( fork( state.mem ), address, bytes );
    return select( state, std::move( step ) );
}

MemoryOutcomes< Unit > MemoryAccess::deallocate(
    State &state, const Expr &address )
{
    auto step = _memory->deallocate( fork( state.mem ), address );
    return select( state, std::move( step ) );
}

MemoryOutcomes< Unit > MemoryAccess::copy( State &state, const Expr &dst,
    const Expr &src, const Expr &extent, mem::OverlapPolicy overlap )
{
    auto step = _memory->copy( fork( state.mem ), dst, src, extent, overlap );
    return select( state, std::move( step ) );
}

MemoryOutcomes< Unit > MemoryAccess::fill( State &state, const Expr &dst,
    const Expr &value, const Expr &extent )
{
    auto step = _memory->fill( fork( state.mem ), dst, value, extent );
    return select( state, std::move( step ) );
}

mem::Memory::Step< Expr > MemoryAccess::allocation_policy(
    const State &state, mem::Memory::Step< Expr > step )
{
    if ( _config.alloc_failure == AllocFail::Never )
        return step;

    auto eligible = ctx().FALSE;
    std::vector< u64 > alloc_outcomes;

    for ( u64 i = 0; i < step.size(); ++i )
    {
        constexpr auto resource_limit = mem::IncompleteKind::ResourceLimit;

        const auto &arm = step[ i ];
        const bool allocates = arm.is_success()
            ? !( arm.value() == null_ptr() ).simplify().is_true()
            : arm.is_incomplete() && arm.incomplete().kind == resource_limit;

        if ( allocates )
        {
            alloc_outcomes.push_back( i );
            eligible = ( eligible || arm.guard ).simplify();
        }
    }

    if ( eligible.is_false() )
        return step;

    const auto failed = ctx().fresh( "heap_alloc_failed", ctx().bool_sort() );
    for ( const auto index : alloc_outcomes )
        step[ index ].guard = ( !failed && step[ index ].guard ).simplify();

    step.add_success( ( failed && eligible ).simplify(),
        fork( state.mem ), null_ptr() );

    return step;
}

MemoryOutcomes< Expr > MemoryAccess::allocate_heap( State &state,
    const mem::AllocRequest &request )
{
    return allocate_heap( state, request, ctx().FALSE );
}

MemoryOutcomes< Expr > MemoryAccess::allocate_heap( State &state,
    const mem::AllocRequest &request, const Expr &overflow )
{
    ASSERT( request.duration == mem::StorageDuration::Heap && !request.scope,
        "runtime heap allocation must not have a stack scope" );

    using Step = mem::Memory::Step< Expr >;
    using AllocStep = mem::Memory::Step< mem::Allocation >;

    ASSERT( overflow.valid() && overflow.is_bool() && &overflow.ctx() == &ctx(),
        "heap allocation overflow must be a boolean in the memory context" );

    const auto exceeded = overflow.simplify();
    if ( exceeded.is_true() )
        return select( state, Step::success( exceeded, fork( state.mem ), null_ptr() ) );

    auto allocated = _memory->allocate( fork( state.mem ), request );

    auto pointer = []( AllocStep::Outcome &arm ) -> Step
    {
        if ( arm.is_success() )
        {
            return Step::success( std::move( arm.guard ),
                std::move( arm.state() ), std::move( arm.value().base ) );
        }

        return Step::failure( std::move( arm.guard ), arm.error() );
    };

    Step step = pointer( allocated[ 0 ] );
    for ( u64 i = 1; i < allocated.size(); ++i )
        step.add( pointer( allocated[ i ] ) );

    if ( !exceeded.is_false() )
    {
        for ( u64 i = 0; i < step.size(); ++i )
            step[ i ].guard = ( !exceeded && step[ i ].guard ).simplify();

        step.add_success( exceeded, fork( state.mem ), null_ptr() );
    }

    return select( state, allocation_policy( state, std::move( step ) ) );
}

bool MemoryAccess::allocate_stack_batch( State &state, mem::ScopeId scope,
    view< u64 > sizes, std::vector< Expr > &addresses )
{
    if ( state.status() != State::Status::Running || !state.path_cond.known_feasible() )
        return false;

    const auto feasible = _queries.may_be_true_on_path( ctx().TRUE, state.path_cond );
    return feasible.has_value() && feasible.value()
        && _memory->allocate_stack_batch( state.mem, scope, sizes, addresses );
}

bool MemoryAccess::allocate_stack_batch( State &state, mem::ScopeId scope,
    view< u64 > sizes, std::vector< u64 > &addresses )
{
    if ( state.status() != State::Status::Running || !state.path_cond.known_feasible() )
        return false;

    const auto feasible = _queries.may_be_true_on_path( ctx().TRUE, state.path_cond );
    return feasible.has_value() && feasible.value()
        && _memory->allocate_stack_batch( state.mem, scope, sizes, addresses );
}

MemoryOutcomes< mem::Allocation > MemoryAccess::allocate(
    State &state, const mem::AllocRequest &request )
{
    return allocate( state, request, ctx().FALSE );
}

MemoryOutcomes< mem::Allocation > MemoryAccess::allocate( State &state,
    const mem::AllocRequest &request, const Expr &overflow )
{
    using Step = mem::Memory::Step< mem::Allocation >;

    ASSERT( overflow.valid() && overflow.is_bool() && &overflow.ctx() == &ctx(),
        "allocation overflow must be a boolean in the memory context" );

    const auto exceeded = overflow.is_false() || overflow.is_true()
        ? overflow : overflow.simplify();
    const auto reason = "allocation extent exceeds pointer width";
    if ( exceeded.is_true() )
        return select( state, Step::resource_limit( exceeded, reason ) );

    auto step = _memory->allocate( fork( state.mem ), request );
    if ( !exceeded.is_false() )
    {
        const auto fits = !exceeded;
        for ( u64 i = 0; i < step.size(); ++i )
            step[ i ].guard = ( fits && step[ i ].guard ).simplify();

        step.add( Step::resource_limit( exceeded, reason ) );
    }

    return select( state, std::move( step ) );
}

MemoryOutcomes< Expr > MemoryAccess::reallocate( State &state,
    const Expr &address, const Expr &extent )
{
    auto step = _memory->reallocate( fork( state.mem ), address, extent );
    return select( state, allocation_policy( state, std::move( step ) ) );
}

MemoryOutcomes< Unit > MemoryAccess::symbolize( State &state,
    const Expr &address, const Expr &extent )
{
    auto step = _memory->symbolize( fork( state.mem ), address, extent );
    return select( state, std::move( step ) );
}

MemoryOutcomes< Unit > MemoryAccess::restore_stack( State &state, const Expr &token )
{
    ASSERT( !state.frames.empty(), "cannot restore stack without a frame" );
    ASSERT( token.valid() && token.is_bv() && &token.ctx() == &ctx()
        && token.width() == layout().ptr_bits, "invalid stack token expression" );

    using Step = mem::Memory::Step< u64 >;
    auto step = Step::invalid_access( ctx().TRUE,
        "STACKRESTORE token is not live in this frame" );

    const auto &frame = state.frame();
    for ( u64 i = 0; i < frame.checkpoints.size(); ++i )
    {
        const auto &checkpoint = frame.checkpoints[ i ];
        auto stack_token = ctx().bv_val( checkpoint.token, layout().ptr_bits );

        const auto matches = ( token == stack_token ).simplify();
        step.first.guard = ( step.first.guard && !matches ).simplify();
        if ( matches.is_false() )
            continue;

        const auto &scopes = frame.dynamic_scopes;
        ASSERT( checkpoint.dynamic_count <= scopes.size(),
            "stack checkpoint is beyond the live dynamic scopes" );

        auto memory = fork( state.mem );

        for ( u64 j = checkpoint.dynamic_count; j < scopes.size(); ++j )
            memory = _memory->retire_scope( std::move( memory ), scopes[ j ] );

        step.add_success( matches, std::move( memory ), i );
    }

    MemoryOutcomes< Unit > outcomes;

    for ( auto &arm : select( state, std::move( step ) ) )
    {
        if ( arm.result.has_value() )
        {
            auto &restored = arm.state->frame();
            const auto index = arm.result.value();
            const auto count = restored.checkpoints[ index ].dynamic_count;

            restored.dynamic_scopes.resize( count );

            restored.checkpoints.resize( index + 1 );
            outcomes.push_back( { arm.state, std::move( arm.guard ), Unit{} } );
        }
        else
        {
            outcomes.push_back( { arm.state, std::move( arm.guard ),
                util::unexpected{ std::move( arm.result.error() ) } } );
        }
    }

    return outcomes;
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

} // namespace sala::sym::exec
