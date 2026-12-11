#include "mem/alloc/concrete.hpp"

#include <algorithm>
#include <iterator>
#include <limits>


namespace sala::sym::mem
{

ConcreteAllocator::AllocResult ConcreteAllocator::allocate( TargetLayout layout,
    const AllocRequest &request, u64 size )
{
    using E = util::unexpected< Error >;

    if ( request.alignment == 0 )
        return E{ Unsupported( "allocation alignment must not be zero" ) };

    if ( request.alignment & ( request.alignment - 1 ) )
        return E{ Unsupported( "allocation requires power of two alignment" ) };

    if ( request.duration == StorageDuration::Stack && !request.scope )
        return E{ Unsupported( "stack allocation requires a scope" ) };

    if ( _next_object == std::numeric_limits< ObjectId >::max() )
        return E{ ResourceLimit( "allocation identities exhausted" ) };

    if ( _next_address == 0 )
        return E{ ResourceLimit( "memory address space exhausted" ) };

    if ( _next_address > layout.max() )
        return E{ ResourceLimit( "allocation cursor exceeds pointer width" ) };

    const u64 remainder = _next_address % request.alignment;
    const u64 padding = remainder == 0 ? 0 : request.alignment - remainder;
    if ( padding > layout.max() - _next_address )
        return E{ ResourceLimit( "allocation alignment exceeds address space" ) };

    const u64 base = _next_address + padding;
    const u64 reserved = std::max< u64 >( size, 1 );
    if ( reserved - 1 > layout.max() - base )
        return E{ ResourceLimit( "allocation size exceeds address space" ) };

    Allocation allocation
    {
        .id = _next_object,
        .base = base,
        .size = size,
        .duration = request.duration,
        .scope = request.scope,
        .permissions = request.permissions
    };

    const auto scope = request.duration == StorageDuration::Stack
        ? request.scope : opt< ScopeId >{};
    _scopes.append( scope, _allocs.size(), [ & ]
    {
        _allocs.push_back( Placement{
            .base = base,
            .size = size,
            .scope = request.scope.value_or( 0 ),
            .duration = request.duration,
            .permissions = request.permissions,
            .has_scope = request.scope.has_value()
        } );
    } );

    ++_next_object;
    _next_address = reserved > layout.max() - base ? 0 : base + reserved;

    return allocation;
}

std::size_t ConcreteAllocator::find_index( u64 address ) const
{
    std::size_t first = 0;
    std::size_t after = _allocs.size();
    while ( first < after )
    {
        const auto middle = first + ( after - first ) / 2;
        if ( _allocs[ middle ].base <= address )
            first = middle + 1;
        else
            after = middle;
    }

    if ( first == 0 )
        return _allocs.size();

    const auto &allocation = _allocs[ first - 1 ];
    if ( address - allocation.base >= std::max< u64 >( allocation.size, 1 ) )
        return _allocs.size();

    return first - 1;
}

bool ConcreteAllocator::live( std::size_t index ) const
{
    const auto word = index / 64;
    return word >= _retired.size()
        || !( _retired[ word ] & ( u64( 1 ) << ( index % 64 ) ) );
}

void ConcreteAllocator::retire( std::size_t index )
{
    const auto word = index / 64;
    while ( _retired.size() <= word )
        _retired.push_back( 0 );

    _retired.mutate( word ) |= u64( 1 ) << ( index % 64 );
}

ConcreteAllocator::Allocation ConcreteAllocator::describe( std::size_t index ) const
{
    const auto &placement = _allocs[ index ];
    return Allocation{
        .id = ObjectId( index ) + 1,
        .base = placement.base,
        .size = placement.size,
        .duration = placement.duration,
        .scope = placement.has_scope
            ? opt< ScopeId >{ placement.scope }
            : opt< ScopeId >{},
        .permissions = placement.permissions,
        .live = live( index )
    };
}

opt< ConcreteAllocator::Allocation > ConcreteAllocator::find( u64 address ) const
{
    const auto index = find_index( address );
    if ( index == _allocs.size() )
        return {};

    return describe( index );
}

opt< Fault > ConcreteAllocator::check_access(
    u64 address, u64 extent, AccessKind kind ) const
{
    if ( address == 0 )
        return InvalidAccess( "null memory access" );

    if ( extent == 0 )
        return InvalidAccess( "empty scalar memory access" );

    const auto index = find_index( address );
    if ( index == _allocs.size() )
        return InvalidAccess( "address does not belong to an allocation" );

    const auto &allocation = _allocs[ index ];
    if ( allocation.size == 0 )
        return InvalidAccess( "access to a zero-size allocation" );

    if ( extent > allocation.size - ( address - allocation.base ) )
        return OutOfBounds( "access crosses allocation boundary" );

    if ( !live( index ) )
        return UseAfterLifetime( "access to a retired allocation" );

    if ( kind == AccessKind::Read && !allocation.permissions.read )
        return PermissionDenied( "read permission denied" );

    if ( kind == AccessKind::Write && !allocation.permissions.write )
        return PermissionDenied( "write permission denied" );

    return {};
}

opt< Fault > ConcreteAllocator::deallocate( u64 address )
{
    if ( address == 0 )
        return {};

    const auto allocation = find( address );
    if ( !allocation )
        return InvalidFree( "free requires an allocation base" );

    if ( address != allocation->base )
        return InvalidFree( "cannot free an interior pointer" );

    if ( allocation->duration != StorageDuration::Heap )
        return InvalidFree( "only heap allocations can be freed" );

    if ( !allocation->live )
        return InvalidFree( "allocation is already freed" );

    retire( allocation->id - 1 );

    return {};
}

void ConcreteAllocator::retire_scope( ScopeId scope )
{
    _scopes.retire( scope, [ & ]( const std::size_t index )
    {
        if ( live( index ) )
            retire( index );
    } );
}

} // namespace sala::sym::mem
