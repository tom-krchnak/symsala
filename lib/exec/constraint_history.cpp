#include "exec/constraint_history.hpp"

#include <algorithm>
#include <bit>
#include <utility>


namespace sala::sym::exec
{
namespace
{

u64 prefix( u64 key, u64 mask )
{
    return key & ~( mask | ( mask - 1 ) );
}

} // namespace

struct ConstraintHistory::Node
{
    struct Entry
    {
        Expr constraint;
        std::size_t index = 0;
    };

    using Entries = std::vector< Entry >;

    u64 key;
    u64 mask = 0;
    Entry first;
    ref< const Entries > collisions;
    ref< Node > left;
    ref< Node > right;
};

ConstraintHistory::ConstraintHistory( ConstraintHistory &&other ) noexcept
    : _root( std::move( other._root ) )
    , _size( std::exchange( other._size, 0 ) )
    , _recent( std::move( other._recent ) )
    , _materialized( std::move( other._materialized ) )
{}

ConstraintHistory &ConstraintHistory::operator=( ConstraintHistory other ) noexcept
{
    swap( other );
    return *this;
}

void ConstraintHistory::swap( ConstraintHistory &other ) noexcept
{
    _root.swap( other._root );
    std::swap( _size, other._size );
    _recent.swap( other._recent );
    _materialized.swap( other._materialized );
}

ConstraintHistory::Node &ConstraintHistory::writable_leaf( ref< Node > &node, u64 key )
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

    if ( !node.unique() )
        node = make_ref< Node >( *node );

    if ( node->mask )
    {
        auto &child = key & node->mask ? node->right : node->left;
        return writable_leaf( child, key );
    }

    return *node;
}

bool ConstraintHistory::insert( const Expr &constraint )
{
    const auto hash = constraint.identity_hash();
    const auto *prior = _root.get();
    while ( prior && prior->mask )
        prior = ( hash & prior->mask ? prior->right : prior->left ).get();

    const bool same_hash = prior && prior->key == hash;
    if ( same_hash )
    {
        if ( prior->first.constraint.identical( constraint ) )
            return false;

        if ( prior->collisions )
        {
            for ( const auto &entry : *prior->collisions )
            {
                if ( entry.constraint.identical( constraint ) )
                    return false;
            }
        }
    }

    Node::Entry pending{ constraint, _size };
    Expr recent = constraint;
    ref< Node::Entries > collisions;
    if ( same_hash )
    {
        collisions = prior->collisions
            ? make_ref< Node::Entries >( *prior->collisions )
            : make_ref< Node::Entries >();
        collisions->push_back( std::move( pending ) );
    }

    auto &leaf = writable_leaf( _root, hash );
    if ( same_hash )
        leaf.collisions = std::move( collisions );
    else
        leaf.first = std::move( pending );
    if ( _size >= recent_limit )
        std::move( _recent.begin() + 1, _recent.end(), _recent.begin() );

    _recent[ std::min( _size, recent_limit - 1 ) ] = std::move( recent );
    ++_size;
    _materialized.reset();

    return true;
}

view< Expr > ConstraintHistory::recent() const
{
    return { _recent.data(), std::min( _size, recent_limit ) };
}

void ConstraintHistory::copy_values( const Node *node,
    std::vector< Expr > &values )
{
    if ( !node )
        return;

    if ( !node->mask )
    {
        values[ node->first.index ] = node->first.constraint;
        if ( node->collisions )
        {
            for ( const auto &entry : *node->collisions )
                values[ entry.index ] = entry.constraint;
        }

        return;
    }

    copy_values( node->left.get(), values );
    copy_values( node->right.get(), values );
}

const std::vector< Expr > &ConstraintHistory::values() const
{
    static const std::vector< Expr > empty;
    if ( !_size )
        return empty;

    if ( !_materialized )
    {
        auto values = make_ref< std::vector< Expr > >( _size );
        copy_values( _root.get(), *values );
        _materialized = std::move( values );
    }

    return *_materialized;
}

} // namespace sala::sym::exec
