#pragma once

#include "expr/context.hpp"

#include <array>
#include <memory>
#include <new>


namespace sala::sym::mem
{

struct StorageByte
{
    Expr value;
    Expr initialized;
};

struct ArrayStorage
{
    ArrayStorage( Expr::Context &ctx, u32 ptr_bits )
        : _bytes( make_array( ctx, ptr_bits, ctx.bv_zero( 8 ) ) )
        , _initialized( make_array( ctx, ptr_bits, ctx.bool_val( false ) ) )
    {}

    StorageByte read( const Expr &index ) const
    {
        ASSERT( index.valid() && &index.ctx() == &_bytes.ctx() );
        ASSERT( index.is_bv() && index.width() == _bytes.sort().index_width() );

        const auto bucket = index.identity_hash() % cache_size;
        if ( _cache )
        {
            const auto &entry = _cache->entries[ bucket ];
            if ( entry.index.valid() && entry.index.identical( index ) )
                return entry.byte;
        }

        StorageByte byte
        {
            select( _bytes, index ).simplify(),
            select( _initialized, index ).simplify()
        };

        if ( !_cache )
        {
            try
            {
                _cache = std::make_shared< Cache >();
            }
            catch ( const std::bad_alloc & )
            {
                return byte;
            }
        }

        _cache->entries[ bucket ] = { index, byte };

        return byte;
    }

    void write( const Expr &index, const StorageByte &byte )
    {
        ASSERT( byte.value.valid() && byte.value.is_bv() && byte.value.width() == 8 );
        ASSERT( byte.initialized.valid() && byte.initialized.is_bool() );

        auto bytes = store( _bytes, index, byte.value );
        auto initialized = store( _initialized, index, byte.initialized );

        _bytes = std::move( bytes );
        _initialized = std::move( initialized );
        _cache.reset();
    }

    void fill( const Expr &start, const Expr &length, const StorageByte &byte )
    {
        auto &ctx = _bytes.ctx();
        auto bytes = ctx.range_fill( _bytes, start, length, byte.value );
        auto initialized = ctx.range_fill( _initialized, start, length, byte.initialized );

        _bytes = std::move( bytes );
        _initialized = std::move( initialized );
        _cache.reset();
    }

    void copy( const Expr &destination, const Expr &source, const Expr &length )
    {
        auto &ctx = _bytes.ctx();
        auto bytes = ctx.range_copy( _bytes, _bytes, length, destination, source );
        auto initialized = ctx.range_copy( _initialized, _initialized, length,
            destination, source );

        _bytes = std::move( bytes );
        _initialized = std::move( initialized );
        _cache.reset();
    }

    void symbolize( const Expr &start, const Expr &length )
    {
        auto &ctx = _bytes.ctx();
        const auto fresh = ctx.fresh( "memory_bytes", _bytes.sort() );
        auto bytes = ctx.range_copy( _bytes, fresh, length, start, start );
        auto initialized = ctx.range_fill( _initialized, start, length, ctx.TRUE );

        _bytes = std::move( bytes );
        _initialized = std::move( initialized );
        _cache.reset();
    }

    void copy( u64 destination, u64 source, u64 length )
    {
        auto &ctx = _bytes.ctx();
        const auto bits = _bytes.sort().index_width();
        copy( ctx.bv_val( destination, bits ), ctx.bv_val( source, bits ),
            ctx.bv_val( length, 64 ) );
    }

private:

    static constexpr u64 cache_size = 64;

    struct CacheEntry
    {
        Expr index;
        StorageByte byte;
    };

    struct Cache
    {
        std::array< CacheEntry, cache_size > entries;
    };

    Expr _bytes;
    Expr _initialized;

    mutable std::shared_ptr< Cache > _cache;

    Expr make_array( Expr::Context &ctx, u32 ptr_bits, Expr value )
    {
        return ctx.const_array( ctx.bv_sort( ptr_bits ), std::move( value ) );
    }
};

} // namespace sala::sym::mem
