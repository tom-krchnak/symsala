#pragma once

#include "mem/types.hpp"

#include <utility>

namespace sala::sym::mem
{

struct Allocator;

class ObjectRange
{
public:
    static opt< ObjectRange > find( const Allocator &allocator,
        const Expr &pointer, u64 extent, AccessKind kind, view< Expr > path );

    u64 base() const { return _base; }
    u64 size() const { return _size; }
    Expr offset( u64 lane ) const;

private:

    ObjectRange( u64 base, u64 size, Expr offset, u64 extent )
        : _base( base )
        , _size( size )
        , _offset( std::move( offset ) )
        , _extent( extent )
    {}

    u64 _base;
    u64 _size;
    Expr _offset;
    u64 _extent;
};

} // namespace sala::sym::mem
