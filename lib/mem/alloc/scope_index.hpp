#pragma once

#include "mem/types.hpp"

#include <bit>
#include <cstddef>
#include <vector>


namespace sala::sym::mem
{

struct ScopeIndex
{
    template< typename Append >
    void append( opt< ScopeId > scope, std::size_t index, Append append_record )
    {
        if ( !scope )
        {
            append_record();
            return;
        }

        auto &indices = writable_scope( *scope );
        indices.push_back( index );
        try
        {
            append_record();
        }
        catch ( ... )
        {
            indices.pop_back();
            throw;
        }
    }

    template< typename Retire >
    void retire( ScopeId scope, Retire retire_record )
    {
        const auto *node = _root.get();
        while ( node && node->mask )
            node = ( scope & node->mask ? node->right : node->left ).get();

        if ( !node || node->key != scope )
            return;

        if ( node->indices )
        {
            for ( const auto index : *node->indices )
                retire_record( index );
        }

        erase( _root, scope );
    }

private:

    using Indices = std::vector< std::size_t >;

    struct Node
    {
        ScopeId key;
        ScopeId mask = 0;
        ref< Indices > indices;
        ref< Node > left;
        ref< Node > right;
    };

    using NodePtr = ref< Node >;
    NodePtr _root;

    static ScopeId prefix( ScopeId key, ScopeId mask )
    {
        return key & ~( mask | ( mask - 1 ) );
    }

    static void detach( NodePtr &node )
    {
        if ( !node.unique() )
            node = make_ref< Node >( *node );
    }

    static Node &writable_leaf( NodePtr &node, ScopeId scope )
    {
        if ( !node )
            node = make_ref< Node >( Node{ .key = scope } );

        const bool matches = node->mask
            ? prefix( scope, node->mask ) == node->key
            : scope == node->key;
        if ( !matches )
        {
            const auto mask = std::bit_floor( scope ^ node->key );
            auto leaf = make_ref< Node >( Node{ .key = scope } );
            auto branch = make_ref< Node >(
                Node{ .key = prefix( scope, mask ), .mask = mask } );

            branch->left = scope & mask ? node : leaf;
            branch->right = scope & mask ? leaf : node;
            node = std::move( branch );

            return *leaf;
        }

        detach( node );
        if ( node->mask )
        {
            auto &child = scope & node->mask ? node->right : node->left;
            return writable_leaf( child, scope );
        }

        return *node;
    }

    static void erase( NodePtr &node, ScopeId scope )
    {
        if ( !node )
            return;

        if ( !node->mask )
        {
            if ( node->key == scope )
                node.reset();
            return;
        }

        if ( prefix( scope, node->mask ) != node->key )
            return;

        detach( node );
        auto &child = scope & node->mask ? node->right : node->left;
        erase( child, scope );

        if ( !node->left || !node->right )
        {
            auto survivor = node->left ? node->left : node->right;
            node = std::move( survivor );
        }
    }

    Indices &writable_scope( ScopeId scope )
    {
        auto &indices = writable_leaf( _root, scope ).indices;
        if ( !indices )
            indices = make_ref< Indices >();
        else if ( !indices.unique() )
            indices = make_ref< Indices >( *indices );

        return *indices;
    }
};

} // namespace sala::sym::mem
