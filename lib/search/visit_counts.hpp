#pragma once

#include "core/error.hpp"
#include "core/types.hpp"

#include <array>


namespace sala::sym::search
{

struct VisitCounts
{
    struct Visit
    {
        u64 first_rank = 0;
        u64 count = 0;
    };

    explicit VisitCounts( u64 instruction_count )
        : _limit( instruction_count )
    {}

    u64 size() const { return _root ? _root->distinct : 0; }

    Visit get( u64 id ) const
    {
        ASSERT( id < _limit, "invalid observation ID" );
        const auto chunk = id / chunk_size;
        u64 first = 0, last = chunk_count();
        const auto *node = _root.get();
        while ( node && last - first > 1 )
        {
            const auto middle = first + ( last - first ) / 2;
            if ( chunk < middle )
            {
                node = node->left.get();
                last = middle;
            }
            else
            {
                node = node->right.get();
                first = middle;
            }
        }

        return node && node->visits
            ? ( *node->visits )[ id % chunk_size ]
            : Visit{};
    }

    void observe( u64 id )
    {
        ASSERT( id < _limit, "invalid observation ID" );
        observe( _root, 0, chunk_count(), id, size() + 1 );
    }

private:

    static constexpr u64 chunk_size = 16;
    using Chunk = std::array< Visit, chunk_size >;

    struct Node
    {
        ref< Node > left;
        ref< Node > right;
        ref< Chunk > visits;
        u64 distinct = 0;
    };

    using NodePtr = ref< Node >;
    NodePtr _root;
    u64 _limit;

    u64 chunk_count() const
    {
        return _limit / chunk_size + ( _limit % chunk_size != 0 );
    }

    static bool observe( NodePtr &node, u64 first, u64 last,
        u64 id, u64 first_rank )
    {
        if ( !node )
            node = make_ref< Node >();
        else if ( !node.unique() )
            node = make_ref< Node >( *node );

        if ( last - first > 1 )
        {
            const auto middle = first + ( last - first ) / 2;
            const bool inserted = id / chunk_size < middle
                ? observe( node->left, first, middle, id, first_rank )
                : observe( node->right, middle, last, id, first_rank );

            if ( inserted )
                ++node->distinct;

            return inserted;
        }

        if ( !node->visits )
            node->visits = make_ref< Chunk >();
        else if ( !node->visits.unique() )
            node->visits = make_ref< Chunk >( *node->visits );

        auto &visit = ( *node->visits )[ id % chunk_size ];
        const bool inserted = visit.first_rank == 0;
        if ( inserted )
        {
            visit.first_rank = first_rank;
            ++node->distinct;
        }

        ++visit.count;
        return inserted;
    }
};

} // namespace sala::sym::search
