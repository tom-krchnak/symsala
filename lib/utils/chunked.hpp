#pragma once

#include "core/types.hpp"

#include <cassert>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <vector>


namespace sala::sym::util
{

template< typename T, std::size_t ChunkSize = 128 >
struct Chunked
{
    static_assert( ChunkSize > 0 );

    Chunked() = default;

    Chunked( const Chunked &other ) noexcept
        : _chunks( other._size ? other._chunks : nullptr )
        , _size( other._size )
    {}

    Chunked( std::initializer_list< T > values )
    {
        for ( const auto &value : values )
            push_back( value );
    }

    Chunked( Chunked &&other ) noexcept
        : _chunks( std::move( other._chunks ) )
        , _size( std::exchange( other._size, 0 ) )
    {}

    Chunked &operator=( Chunked other ) noexcept
    {
        _chunks.swap( other._chunks );
        std::swap( _size, other._size );
        return *this;
    }

    std::size_t size() const { return _size; }
    bool empty() const { return _size == 0; }

    const T &operator[]( std::size_t index ) const
    {
        assert( index < _size );
        const auto &chunk = ( *_chunks )[ index / ChunkSize ];
        return ( *chunk )[ index % ChunkSize ];
    }

    const T &back() const { return ( *this )[ _size - 1 ]; }
    const T &front() const { return ( *this )[ 0 ]; }

    T &mutate( std::size_t index )
    {
        assert( index < _size );
        return writable( index / ChunkSize )[ index % ChunkSize ];
    }

    void push_back( T value )
    {
        if ( _size == 0 && _chunks && !_chunks->empty() )
        {
            if ( _chunks.unique() && ( *_chunks )[ 0 ].unique() )
            {
                ( *_chunks )[ 0 ]->push_back( std::move( value ) );
                ++_size;
                return;
            }

            _chunks.reset();
        }

        if ( _size % ChunkSize == 0 )
        {
            auto chunk = make_ref< Chunk >();
            chunk->reserve( ChunkSize );
            chunk->push_back( std::move( value ) );
            writable_directory().push_back( std::move( chunk ) );
        }
        else
            writable( _size / ChunkSize ).push_back( std::move( value ) );

        ++_size;
    }

    void clear() noexcept
    {
        _chunks.reset();
        _size = 0;
    }

    void truncate( std::size_t size )
    {
        assert( size <= _size );
        if ( size == _size )
            return;
        if ( size == 0 )
        {
            if ( _chunks.unique() && ( *_chunks )[ 0 ].unique() )
            {
                ( *_chunks )[ 0 ]->clear();
                _chunks->resize( 1 );
                _size = 0;
            }
            else
                clear();

            return;
        }

        const auto last = ( size - 1 ) / ChunkSize;
        const auto tail = ( size - 1 ) % ChunkSize + 1;
        const auto &original = ( *_chunks )[ last ];
        ref< Chunk > prefix;

        if ( tail != original->size()
            && ( !_chunks.unique() || !original.unique() ) )
        {
            prefix = make_ref< Chunk >();
            prefix->reserve( ChunkSize );
            prefix->insert( prefix->end(), original->begin(),
                original->begin() + tail );
        }

        auto &directory = writable_directory();
        if ( prefix )
            directory[ last ] = std::move( prefix );
        else
        {
            auto &chunk = *directory[ last ];
            while ( chunk.size() > tail )
                chunk.pop_back();
        }

        directory.resize( last + 1 );
        _size = size;
    }

    struct const_iterator
    {
        using iterator_category = std::forward_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = const T *;
        using reference = const T &;

        const Chunked *owner = nullptr;
        std::size_t index = 0;

        reference operator*() const { return ( *owner )[ index ]; }
        pointer operator->() const { return &**this; }
        const_iterator &operator++() { ++index; return *this; }
        const_iterator operator++( int ) { auto old = *this; ++*this; return old; }
        bool operator==( const const_iterator & ) const = default;
    };

    const_iterator begin() const { return { this, 0 }; }
    const_iterator end() const { return { this, _size }; }

private:

    using Chunk = std::vector< T >;
    using Directory = std::vector< ref< Chunk > >;
    ref< Directory > _chunks;
    std::size_t _size = 0;

    Directory &writable_directory()
    {
        if ( !_chunks )
            _chunks = make_ref< Directory >();
        else if ( !_chunks.unique() )
            _chunks = make_ref< Directory >( *_chunks );

        return *_chunks;
    }

    Chunk &writable( std::size_t index )
    {
        auto &chunk = writable_directory()[ index ];
        if ( !chunk.unique() )
        {
            auto copy = make_ref< Chunk >();
            copy->reserve( ChunkSize );
            copy->insert( copy->end(), chunk->begin(), chunk->end() );
            chunk = std::move( copy );
        }
        return *chunk;
    }
};

} // namespace sala::sym::util
