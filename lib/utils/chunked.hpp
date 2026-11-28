#pragma once

#include <cassert>
#include <cstddef>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>


namespace sala::sym::util
{

template< typename T, std::size_t ChunkSize = 128 >
struct Chunked
{
    static_assert( ChunkSize > 0 );

    Chunked() = default;
    Chunked( const Chunked & ) = default;

    Chunked( Chunked &&other ) noexcept
        : _chunks( std::move( other._chunks ) )
        , _size( std::exchange( other._size, 0 ) )
    {
        other._chunks.clear();
    }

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
        return ( *_chunks[ index / ChunkSize ] )[ index % ChunkSize ];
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
        if ( _size % ChunkSize == 0 )
        {
            auto chunk = std::make_shared< Chunk >();
            chunk->reserve( ChunkSize );
            chunk->push_back( std::move( value ) );
            _chunks.push_back( std::move( chunk ) );
        }
        else
            writable( _chunks.size() - 1 ).push_back( std::move( value ) );

        ++_size;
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
    std::vector< std::shared_ptr< Chunk > > _chunks;
    std::size_t _size = 0;

    Chunk &writable( std::size_t index )
    {
        auto &chunk = _chunks[ index ];
        if ( !chunk.unique() )
        {
            auto copy = std::make_shared< Chunk >();
            copy->reserve( ChunkSize );
            copy->insert( copy->end(), chunk->begin(), chunk->end() );
            chunk = std::move( copy );
        }
        return *chunk;
    }
};

} // namespace sala::sym::util
