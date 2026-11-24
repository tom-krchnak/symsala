#include "mem/alloc/concrete.hpp"

#include <algorithm>
#include <iterator>
#include <limits>


namespace sala::sym::mem
{

Allocator::AllocResult Allocator::allocate( TargetLayout layout,
    const AllocRequest &request, u64 size )
{
    if ( request.alignment == 0 )
        return util::unexpected{ Unsupported( "allocation alignment must not be zero" ) };

    if ( request.alignment & ( request.alignment - 1 ) )
        return util::unexpected{
            Unsupported( "allocation requires power of two alignment" ) };

    if ( request.duration == StorageDuration::Stack && !request.scope )
        return util::unexpected{ Unsupported( "stack allocation requires a scope" ) };

    if ( _next_object == std::numeric_limits< ObjectId >::max() )
        return util::unexpected{ ResourceLimit( "allocation identities exhausted" ) };

    if ( _next_address == 0 )
        return util::unexpected{ ResourceLimit( "memory address space exhausted" ) };

    if ( _next_address > layout.max() )
        return util::unexpected{
            ResourceLimit( "allocation cursor exceeds pointer width" ) };

    const u64 remainder = _next_address % request.alignment;
    const u64 padding = remainder == 0 ? 0 : request.alignment - remainder;
    if ( padding > layout.max() - _next_address )
        return util::unexpected{
            ResourceLimit( "allocation alignment exceeds address space" ) };

    const u64 base = _next_address + padding;
    const u64 reserved = std::max< u64 >( size, 1 );
    if ( reserved - 1 > layout.max() - base )
        return util::unexpected{
            ResourceLimit( "allocation size exceeds address space" ) };

    Allocation allocation{ _next_object, base, size, request.duration,
        request.scope, request.permissions };
    _allocs.push_back( allocation );

    ++_next_object;
    _next_address = reserved > layout.max() - base ? 0 : base + reserved;

    return allocation;
}

const Allocator::Allocation *Allocator::find( u64 address ) const
{
    const auto after = std::upper_bound( _allocs.begin(), _allocs.end(), address,
        []( u64 address, const Allocation &allocation ) { return address < allocation.base; } );
    if ( after == _allocs.begin() )
        return nullptr;

    const auto &allocation = *std::prev( after );
    if ( address - allocation.base >= std::max< u64 >( allocation.size, 1 ) )
        return nullptr;

    return &allocation;
}

opt< Fault > Allocator::check_access( u64 address, u64 extent, AccessKind kind ) const
{
    if ( address == 0 )
        return InvalidAccess( "null memory access" );

    if ( extent == 0 )
        return InvalidAccess( "empty scalar memory access" );

    const auto *allocation = find( address );
    if ( !allocation )
        return InvalidAccess( "address does not belong to an allocation" );

    if ( allocation->size == 0 )
        return InvalidAccess( "access to a zero-size allocation" );

    if ( extent > allocation->size - ( address - allocation->base ) )
        return OutOfBounds( "access crosses allocation boundary" );

    if ( !allocation->live )
        return UseAfterLifetime( "access to a retired allocation" );

    if ( kind == AccessKind::Read && !allocation->permissions.read )
        return PermissionDenied( "read permission denied" );

    if ( kind == AccessKind::Write && !allocation->permissions.write )
        return PermissionDenied( "write permission denied" );

    return {};
}

opt< Fault > Allocator::deallocate( u64 address )
{
    if ( address == 0 )
        return {};

    const auto *allocation = find( address );
    if ( !allocation )
        return InvalidFree( "free requires an allocation base" );

    if ( address != allocation->base )
        return InvalidFree( "cannot free an interior pointer" );

    if ( allocation->duration != StorageDuration::Heap )
        return InvalidFree( "only heap allocations can be freed" );

    if ( !allocation->live )
        return InvalidFree( "allocation is already freed" );

    const auto index = allocation - _allocs.data();
    _allocs[ index ].live = false;

    return {};
}

void Allocator::retire_scope( ScopeId scope )
{
    for ( auto &allocation : _allocs )
    {
        if ( allocation.duration != StorageDuration::Stack )
            continue;
        if ( allocation.scope != scope )
            continue;

        allocation.live = false;
    }
}

} // namespace sala::sym::mem
