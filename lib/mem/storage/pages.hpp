#pragma once

#include "mem/storage/byte.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <limits>
#include <vector>

namespace sala::sym::mem
{

struct SparsePageStorage
{
    using Byte = mem::Byte;

    static constexpr u64 page_size = 256;

    const Byte &read( u64 address ) const
    {
        const auto found = _pages.find( address / page_size );
        if ( found != _pages.end() )
            return ( *found->second )[ address % page_size ];

        static const Byte empty;
        return empty;
    }

    Byte &write( u64 address )
    {
        auto &page = _pages[ address / page_size ];
        if ( !page )
            page = std::make_shared< Page >();
        else if ( !page.unique() )
            page = std::make_shared< Page >( *page );

        return ( *page )[ address % page_size ];
    }

    void copy( u64 dest, u64 source, u64 length )
    {
        if ( length == 0 || dest == source )
            return;

        ASSERT( length - 1 <= std::numeric_limits< u64 >::max() - source );
        ASSERT( length - 1 <= std::numeric_limits< u64 >::max() - dest );

        const bool matching_offsets = dest % page_size == source % page_size;
        if ( !matching_offsets || length < page_size )
            return copy_bytes( dest, source, length );

        const auto offset = source % page_size;
        const auto head = offset == 0 ? 0 : std::min( length, page_size - offset );
        const auto middle = ( length - head ) / page_size * page_size;
        const auto tail = length - head - middle;
        const bool backward = dest > source && dest - source < length;

        if ( backward )
        {
            if ( tail )
                copy_bytes( dest + head + middle, source + head + middle, tail );
            if ( middle )
                copy_pages( dest + head, source + head, middle );
            if ( head )
                copy_bytes( dest, source, head );
        }
        else
        {
            if ( head )
                copy_bytes( dest, source, head );
            if ( middle )
                copy_pages( dest + head, source + head, middle );
            if ( tail )
                copy_bytes( dest + head + middle, source + head + middle, tail );
        }
    }

    template< typename Function >
    void for_each_populated( Function &&function ) const
    {
        for ( const auto &[ number, page ] : _pages )
        {
            for ( u64 i = 0; i < page_size; ++i )
            {
                const auto &byte = ( *page )[ i ];
                if ( !byte.is_empty() )
                    function( number * page_size + i, byte );
            }
        }
    }

private:

    using Page = std::array< Byte, page_size >;
    std::map< u64, std::shared_ptr< Page > > _pages;

    void copy_bytes( u64 dest, u64 source, u64 length )
    {
        if ( dest > source && dest - source < length )
        {
            for ( u64 i = length; i > 0; --i )
            {
                const auto byte = read( source + i - 1 );
                write( dest + i - 1 ) = byte;
            }
        }
        else
        {
            for ( u64 i = 0; i < length; ++i )
            {
                const auto byte = read( source + i );
                write( dest + i ) = byte;
            }
        }
    }

    void copy_pages( u64 dest, u64 source, u64 length )
    {
        const auto first = source / page_size;
        const auto count = length / page_size;
        const auto target = dest / page_size;

        std::vector< std::pair< u64, std::shared_ptr< Page > > > snapshot;

        for ( auto it = _pages.lower_bound( first );
            it != _pages.end() && it->first - first < count; ++it )
        {
            snapshot.emplace_back( target + it->first - first, it->second );
        }

        const auto begin = _pages.lower_bound( target );
        const auto end = _pages.upper_bound( target + count - 1 );
        _pages.erase( begin, end );

        for ( auto &[ number, page ] : snapshot )
            _pages.emplace( number, std::move( page ) );
    }
};

} // namespace sala::sym::mem
