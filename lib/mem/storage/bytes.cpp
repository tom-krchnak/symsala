#include "mem/storage/bytes.hpp"

#include <iterator>

namespace sala::sym::mem
{

ByteStorage::ObjectMap &ByteStorage::writable_objects()
{
    if ( !_objects )
        _objects = make_ref< ObjectMap >();
    else if ( !_objects.unique() )
        _objects = make_ref< ObjectMap >( *_objects );

    return *_objects;
}

const ByteStorage::Object *ByteStorage::object_at( u64 address ) const
{
    const auto after = _objects->upper_bound( address );
    if ( after == _objects->begin() )
        return nullptr;

    const auto &[ base, object ] = *std::prev( after );
    return address - base < object.size ? &object : nullptr;
}

bool ByteStorage::overlaps_object( u64 base, u64 length ) const
{
    if ( !_objects || !length )
        return false;

    const auto after = _objects->upper_bound( base );
    if ( after != _objects->end() && after->first - base < length )
        return true;

    if ( after == _objects->begin() )
        return false;

    const auto &[ first, object ] = *std::prev( after );
    return base - first < object.size;
}

bool ByteStorage::initialized_on_pages( u64 base, u64 size ) const
{
    if ( is_array() || overlaps_object( base, size ) )
        return false;

    ASSERT( !size || size - 1 <= _layout.max() - base );
    for ( u64 i = 0; i < size; ++i )
    {
        if ( sparse().read( base + i ).is_empty() )
            return false;
    }

    return true;
}

void ByteStorage::localize( const ObjectRange &region )
{
    ASSERT( !is_array() && region.size() );
    const auto base = region.base();
    if ( _objects )
    {
        const auto existing = _objects->find( base );
        if ( existing != _objects->end() )
        {
            ASSERT( existing->second.size == region.size() );
            return;
        }

        ASSERT( !overlaps_object( base, region.size() ) );
    }

    ArrayStorage cells( *_ctx, _layout.ptr_bits );
    sparse().for_each_populated_in( base, region.size(),
        [ & ]( u64 addr, const Byte &byte )
        {
            cells.write( index( addr - base ), describe( byte ) );
        } );

    writable_objects().emplace( base,
        Object{ base, region.size(), std::move( cells ) } );
}

StorageByte ByteStorage::read_local( const ObjectRange &region, u64 lane ) const
{
    auto &cells = _objects->at( region.base() ).cells;
    return cells.read( region.offset( lane ) );
}

void ByteStorage::write_local( const ObjectRange &region,
    u64 lane, const StorageByte &byte )
{
    auto &cells = writable_objects().at( region.base() ).cells;
    cells.write( region.offset( lane ), byte );
}

void ByteStorage::promote()
{
    if ( is_array() )
        return;

    ArrayStorage candidate( *_ctx, _layout.ptr_bits );
    sparse().for_each_populated( [ & ]( u64 address, const Byte &byte )
    {
        if ( !_objects || !object_at( address ) )
            candidate.write( index( address ), describe( byte ) );
    } );

    if ( _objects )
    {
        for ( const auto &[ base, object ] : *_objects )
            candidate.import_object( object.cells, base, object.size );
    }

    _storage = std::move( candidate );
    _objects.reset();
}

} // namespace sala::sym::mem
