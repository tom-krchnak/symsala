#pragma once

#include "mem/storage/byte.hpp"

#include <algorithm>
#include <array>
#include <bit>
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
        const auto number = address / page_size;
        const auto *node = _root.get();
        while ( node && node->mask )
            node = ( number & node->mask ? node->right : node->left ).get();

        if ( node && node->key == number && node->page )
            return ( *node->page )[ address % page_size ];

        static const Byte empty;
        return empty;
    }

    Byte &write( u64 address )
    {
        auto &page = writable_leaf( _root, address / page_size ).page;
        if ( !page )
            page = make_ref< Page >();
        else if ( !page.unique() )
            page = make_ref< Page >( *page );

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
        for_each_page( _root, 0, std::numeric_limits< u64 >::max(),
            [ & ]( u64 number, const auto &page )
            {
                for ( u64 i = 0; i < page_size; ++i )
                {
                    const auto &byte = ( *page )[ i ];
                    if ( !byte.is_empty() )
                        function( number * page_size + i, byte );
                }
            } );
    }

private:

    using Page = std::array< Byte, page_size >;

    struct Node
    {
        u64 key;
        u64 mask = 0;
        ref< Page > page;
        ref< Node > left;
        ref< Node > right;
    };

    using NodePtr = ref< Node >;
    NodePtr _root;

    static u64 prefix( u64 key, u64 mask )
    {
        return key & ~( mask | ( mask - 1 ) );
    }

    static void detach( NodePtr &node )
    {
        if ( !node.unique() )
            node = make_ref< Node >( *node );
    }

    static Node &writable_leaf( NodePtr &node, u64 key )
    {
        if ( !node )
            node = make_ref< Node >( Node{ .key = key } );

        const bool matches = node->mask
            ? prefix( key, node->mask ) == node->key
            : key == node->key;
        if ( !matches )
        {
            const auto mask = std::bit_floor( key ^ node->key );
            auto leaf = make_ref< Node >( Node{ .key = key } );

            auto branch = make_ref< Node >(
                Node{ .key = prefix( key, mask ), .mask = mask } );
            branch->left = key & mask ? node : leaf;
            branch->right = key & mask ? leaf : node;

            node = std::move( branch );
            return *leaf;
        }

        detach( node );

        if ( node->mask )
        {
            auto &leaf =  key & node->mask ? node->right : node->left;
            return writable_leaf( leaf, key );
        }

        return *node;
    }

    static u64 last_key( const Node &node )
    {
        return node.mask ? node.key | node.mask | ( node.mask - 1 ) : node.key;
    }

    template< typename Function >
    static void for_each_page( const NodePtr &node, u64 first, u64 last,
        Function &&function )
    {
        if ( !node || node->key > last || last_key( *node ) < first )
            return;

        if ( !node->mask )
        {
            if ( node->page )
                function( node->key, node->page );

            return;
        }

        for_each_page( node->left, first, last, function );
        for_each_page( node->right, first, last, function );
    }

    static void erase_pages( NodePtr &node, u64 first, u64 last )
    {
        if ( !node || node->key > last || last_key( *node ) < first )
            return;

        if ( first <= node->key && last_key( *node ) <= last )
        {
            node.reset();
            return;
        }

        detach( node );
        erase_pages( node->left, first, last );
        erase_pages( node->right, first, last );

        if ( !node->left || !node->right )
        {
            auto survivor = node->left ? node->left : node->right;
            node = std::move( survivor );
        }
    }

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

        std::vector< std::pair< u64, ref< Page > > > snapshot;
        for_each_page( _root, first, first + count - 1,
            [ & ]( u64 number, const auto &page )
            {
                snapshot.emplace_back( target + number - first, page );
            } );

        erase_pages( _root, target, target + count - 1 );

        for ( auto &[ number, page ] : snapshot )
            writable_leaf( _root, number ).page = std::move( page );
    }
};

} // namespace sala::sym::mem
