#pragma once

#include "expr/expr.hpp"

namespace sala::sym::mem
{
struct ByteStorage;
struct StorageByte;
}

namespace sala::sym::mem::ops
{

class PageWindow
{
public:
    static constexpr u64 limit = 32;

    static opt< PageWindow > find( const Expr &start, u64 bytes );
    u64 first() const { return _first; }
    u64 span() const { return _starts - 1 + _bytes; }

    StorageByte read( const ByteStorage &storage, u64 byte_offset ) const;
    bool try_store( ByteStorage &storage, const Expr &value ) const;

private:

    PageWindow( const Expr &start, u64 first, u64 starts, u64 bytes )
        : _start( start )
        , _first( first )
        , _starts( starts )
        , _bytes( bytes )
    {}

    Expr _start;
    u64 _first;
    u64 _starts;
    u64 _bytes;
};

} // namespace sala::sym::mem::ops
