#include "mem/alloc/symbolic.hpp"

#include "expr/context.hpp"

#include <algorithm>
#include <limits>


namespace sala::sym::mem
{

SymbolicAllocator::SymbolicAllocator( Expr::Context &ctx, TargetLayout layout,
        Expr next_address, ObjectId next_object )
    : _ctx( &ctx )
    , _layout( layout )
    , _next_address( std::move( next_address ) )
    , _next_object( next_object )
{
    ASSERT( _next_address.valid() );
    ASSERT( &_next_address.ctx() == _ctx );
    ASSERT( _next_address.is_bv() );
    ASSERT( _next_address.width() == _layout.ptr_bits + 1 );
}

void SymbolicAllocator::check_pointer( const Expr &ptr ) const
{
    ASSERT( ptr.valid() && &ptr.ctx() == _ctx );
    ASSERT( ptr.is_bv() && ptr.width() == _layout.ptr_bits );
}

void SymbolicAllocator::import( Allocation allocation )
{
    check_pointer( allocation.base );
    check_pointer( allocation.size );
    ASSERT( allocation.present.valid() && &allocation.present.ctx() == _ctx
        && allocation.present.is_bool() );
    ASSERT( allocation.alive.valid() && &allocation.alive.ctx() == _ctx
        && allocation.alive.is_bool() );
    append( std::move( allocation ) );
}

void SymbolicAllocator::append( Allocation allocation )
{
    const auto scope = allocation.duration == StorageDuration::Stack
            && !allocation.alive.is_false()
        ? allocation.scope : opt< ScopeId >{};
    _scopes.append( scope, _allocations.size(), [ & ]
    {
        _allocations.push_back( std::move( allocation ) );
    } );
}

SymbolicAllocator::AllocResult
SymbolicAllocator::allocate( const AllocRequest &request )
{
    using E = util::unexpected< mem::Error >;
    const auto is_power_of_2 = []( u64 v ) { return ( v & ( v - 1 ) ) == 0; };

    check_pointer( request.size );
    if ( request.alignment == 0 || !is_power_of_2( request.alignment ) )
        return E{ Unsupported( "allocation requires power of two alignment" ) };
    if ( request.duration == StorageDuration::Stack && !request.scope )
        return E{ Unsupported( "stack allocation requires a scope" ) };
    if ( _next_object == std::numeric_limits< ObjectId >::max() )
        return E{ ResourceLimit( "allocation identities exhausted" ) };
    if ( request.alignment > _layout.max() )
        return E{ ResourceLimit( "allocation alignment exceeds address space" ) };

    auto &ctx = *_ctx;
    const auto bits = _layout.ptr_bits + 1;

    const auto one = ctx.bv_one( bits );
    const auto max = ctx.bv_val( _layout.max(), bits );
    const auto size = zext( request.size, 1 );

    const auto reserved = ite( size == ctx.bv_zero( bits ), one, size );
    const auto mask = ctx.bv_val( request.alignment - 1, bits );
    const auto aligned = ( ( _next_address + mask ) & ~mask ).simplify();

    const auto room = ule( aligned, max );
    const auto fits = ule( reserved, max + one - aligned );
    const auto guard = ( room && fits ).simplify();

    if ( guard.is_false() )
        return E{ ResourceLimit( "allocation size exceeds address space" ) };

    const auto base = extract( aligned, _layout.ptr_bits - 1, 0 ).simplify();
    auto next = ite( guard, aligned + reserved, _next_address ).simplify();

    append( Allocation
    {
        .id = _next_object,
        .base = base,
        .size = request.size.simplify(),
        .present = guard,
        .alive = ctx.bool_val( true ),
        .duration = request.duration,
        .scope = request.scope,
        .permissions = request.permissions
    } );

    _next_address = std::move( next );
    return Placement{ guard, _next_object++, base };
}

AllocationAccess SymbolicAllocator::check_access( const Expr &ptr,
    u64 extent, AccessKind kind ) const
{
    const auto width = extent <= _layout.max() ? _layout.ptr_bits : 64;
    return check_access( ptr, _ctx->bv_val( extent, width ), kind );
}

AllocationAccess SymbolicAllocator::check_access( const Expr &ptr,
    const Expr &extent, AccessKind kind ) const
{
    check_pointer( ptr );
    ASSERT( extent.valid() && &extent.ctx() == _ctx && extent.is_bv() );

    auto &ctx = *_ctx;
    const auto maximum = std::max( _layout.ptr_bits, extent.width() );
    ASSERT( maximum < std::numeric_limits< u32 >::max() );

    const auto bits = maximum + 1;
    const auto address = zext( ptr, bits - _layout.ptr_bits );
    const auto length = zext( extent, bits - extent.width() );
    const auto empty_access = extent == ctx.bv_zero( extent.width() );

    auto nonempty = ctx.bool_val( false );
    auto bounded = nonempty;
    auto alive = nonempty;
    auto permitted = nonempty;

    for ( const auto &allocation : _allocations )
    {
        const auto base = zext( allocation.base, bits - _layout.ptr_bits );
        const auto size = zext( allocation.size, bits - _layout.ptr_bits );
        const auto offset = address - base;

        const auto empty = size == ctx.bv_zero( bits );
        const auto reserved = ite( empty, ctx.bv_one( bits ), size );

        const auto within = allocation.present
            && uge( address, base ) && ult( offset, reserved );
        const auto accessible = within && !empty;
        const auto fits = !empty_access && ule( length, size - offset );

        const auto in_bounds = accessible && fits;
        const auto live = in_bounds && allocation.alive;
        const bool permission = kind == AccessKind::Read
            ? allocation.permissions.read : allocation.permissions.write;

        nonempty = nonempty || accessible;
        bounded = bounded || in_bounds;
        alive = alive || live;

        if ( permission )
            permitted = permitted || live;
    }

    AllocationAccess result{ permitted.simplify(), {} };

    auto add = [ & ]( Expr guard, Fault fault )
    {
        guard = guard.simplify();
        if ( !guard.is_false() )
            result.faults.push_back( GuardedFault
                { std::move( guard ), std::move( fault ) } );
    };

    add( empty_access,
        InvalidAccess( "empty scalar memory access" ) );
    add( !empty_access && !nonempty,
        InvalidAccess( "address does not belong to a nonempty allocation" ) );
    add( !empty_access && nonempty && !bounded,
        OutOfBounds( "access crosses allocation boundary" ) );
    add( bounded && !alive,
        UseAfterLifetime( "access to a retired allocation" ) );
    add( alive && !permitted,
        PermissionDenied( "access permission denied" ) );

    return result;
}

Expr SymbolicAllocator::deallocate( const Expr &ptr )
{
    check_pointer( ptr );
    auto &ctx = *_ctx;
    auto valid = ( ptr == ctx.bv_zero( _layout.ptr_bits ) ).simplify();
    if ( valid.is_true() )
        return valid;

    auto next = _allocations;

    for ( std::size_t i = 0; i < next.size(); ++i )
    {
        const auto &allocation = next[ i ];
        if ( allocation.duration != StorageDuration::Heap )
            continue;

        const auto match = allocation.present && ( ptr == allocation.base );
        valid = valid || ( match && allocation.alive );
        auto alive = ( allocation.alive && !match ).simplify();
        if ( !alive.identical( allocation.alive ) )
            next.mutate( i ).alive = std::move( alive );
    }

    valid = valid.simplify();
    _allocations = std::move( next );
    return valid;
}

void SymbolicAllocator::retire_scope( ScopeId scope )
{
    _scopes.retire( scope, [ & ]( const std::size_t index )
    {
        auto dead = _ctx->bool_val( false );
        _allocations.mutate( index ).alive = std::move( dead );
    } );
}

} // namespace sala::sym::mem
