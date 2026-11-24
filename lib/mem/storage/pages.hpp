#pragma once

#include "mem/storage/byte.hpp"

#include <array>
#include <map>
#include <memory>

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

    void copy( u64 destination, u64 source, u64 length )
    {
        if ( destination == source )
            return;

        if ( destination > source && destination - source < length )
        {
            for ( u64 i = length; i > 0; --i )
            {
                const auto byte = read( source + i - 1 );
                write( destination + i - 1 ) = byte;
            }
        }
        else
        {
            for ( u64 i = 0; i < length; ++i )
            {
                const auto byte = read( source + i );
                write( destination + i ) = byte;
            }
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
};

} // namespace sala::sym::mem
