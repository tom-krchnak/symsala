#pragma once

#include "expr/context.hpp"

#include <algorithm>
#include <array>
#include <limits>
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
        check_index( index );

        const auto address = index.numeral_u64();
        const auto bucket = cache_bucket( index, address );
        if ( _cache )
        {
            const auto &entry = _cache->entries[ bucket ];
            if ( entry.index.valid() && entry.index.identical( index ) )
                return entry.byte;
        }

        auto &ctx = _bytes.ctx();

        if ( address && complete() )
            return { ctx.bv_zero( 8 ), ctx.FALSE };

        StorageByte byte
        {
            ctx.simplify_select( _bytes, index ),
            ctx.simplify_select( _initialized, index )
        };

        if ( auto *cache = read_cache() )
            remember( *cache, bucket, { index, byte, address.has_value() } );

        return byte;
    }

    void write( const Expr &index, const StorageByte &byte )
    {
        ASSERT( byte.value.valid() && byte.value.is_bv() && byte.value.width() == 8 );
        ASSERT( byte.initialized.valid() && byte.initialized.is_bool() );

        auto bytes = store( _bytes, index, byte.value );
        auto initialized = store( _initialized, index, byte.initialized );

        const auto address = index.numeral_u64();
        if ( address )
        {
            const auto bucket = cache_bucket( index, address );
            CacheEntry entry{ index, byte, true };
            if ( auto *cache = write_cache() )
            {
                forget_symbolic( *cache );
                remember( *cache, bucket, std::move( entry ) );
            }
        }
        else
            invalidate();

        publish( std::move( bytes ), std::move( initialized ) );
    }

    void fill( const Expr &start, const Expr &length, const StorageByte &byte )
    {
        check_range( start, length );
        check_byte( byte );

        if ( length.numeral_u64() == 0 )
            return;

        if ( const auto range = small_range( start, length, small_limit() ) )
        {
            auto next = *this;
            for ( u64 i = 0; i < range->length; ++i )
                next.write( index( range->start + i ), byte );

            *this = std::move( next );
            return;
        }

        auto &ctx = _bytes.ctx();
        auto bytes = ctx.range_fill( _bytes, start, length, byte.value );
        auto initialized = ctx.range_fill( _initialized, start, length, byte.initialized );

        invalidate();
        publish( std::move( bytes ), std::move( initialized ) );
    }

    void copy( const Expr &destination, const Expr &source, const Expr &length )
    {
        check_range( destination, length );
        check_index( source );
        if ( length.numeral_u64() == 0 )
            return;

        const auto dst = small_range( destination, length, small_limit() );
        const auto src = small_range( source, length, small_limit() );
        const bool small_copy = dst && src
            && ( dst->length <= 16 || cached_range( *src ) );
        if ( small_copy )
        {
            auto snapshot = *this;
            std::array< StorageByte, cache_size > copied;
            for ( u64 i = 0; i < src->length; ++i )
                copied[ i ] = snapshot.read( index( src->start + i ) );

            auto next = *this;
            for ( u64 i = 0; i < dst->length; ++i )
                next.write( index( dst->start + i ), copied[ i ] );

            *this = std::move( next );
            return;
        }

        auto &ctx = _bytes.ctx();
        auto bytes = ctx.range_copy( _bytes, _bytes, length, destination, source );
        auto initialized = ctx.range_copy( _initialized, _initialized, length,
            destination, source );

        invalidate();
        publish( std::move( bytes ), std::move( initialized ) );
    }

    void symbolize( const Expr &start, const Expr &length )
    {
        check_range( start, length );
        if ( length.numeral_u64() == 0 )
            return;

        auto &ctx = _bytes.ctx();
        const auto fresh = ctx.fresh( "memory_bytes", _bytes.sort() );
        if ( const auto range = small_range( start, length, small_limit() ) )
        {
            auto next = *this;
            for ( u64 i = 0; i < range->length; ++i )
            {
                const auto at = index( range->start + i );
                next.write( at, { select( fresh, at ), ctx.TRUE } );
            }

            *this = std::move( next );
            return;
        }

        auto bytes = ctx.range_copy( _bytes, fresh, length, start, start );
        auto initialized = ctx.range_fill( _initialized, start, length, ctx.TRUE );

        invalidate();
        publish( std::move( bytes ), std::move( initialized ) );
    }

    void import_object( const ArrayStorage &source, u64 base, u64 size )
    {
        const auto start = index( base );
        const auto zero = index( 0 );
        const auto length = _bytes.ctx().bv_val( size, 64 );
        source.check_index( zero );

        auto &ctx = _bytes.ctx();
        auto bytes = ctx.range_copy( _bytes, source._bytes, length, start, zero );
        auto initialized = ctx.range_copy( _initialized, source._initialized,
            length, start, zero );

        invalidate();
        publish( std::move( bytes ), std::move( initialized ) );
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
        bool concrete = false;
    };

    struct Cache
    {
        std::array< CacheEntry, cache_size > entries;
        u64 size = 0;
        bool complete = true;
        bool has_symbolic = false;
    };

    struct ConcreteRange
    {
        u64 start;
        u64 length;
    };

    Expr _bytes;
    Expr _initialized;
    bool _pristine = true;

    mutable ref< Cache > _cache;

    bool complete() const
    {
        return _cache ? _cache->complete : _pristine;
    }

    static u64 cache_bucket( const Expr &index, opt< u64 > address )
    {
        return ( address ? *address : index.identity_hash() ) % cache_size;
    }

    Cache *read_cache() const
    {
        if ( !_cache )
        {
            try
            {
                auto cache = make_ref< Cache >();
                cache->complete = _pristine;
                _cache = std::move( cache );
            }
            catch ( const std::bad_alloc & )
            {
                return nullptr;
            }
        }

        return _cache.get();
    }

    Cache *write_cache()
    {
        try
        {
            if ( read_cache() && !_cache.unique() )
                _cache = make_ref< Cache >( *_cache );
        }
        catch ( const std::bad_alloc & )
        {
            invalidate();
            return nullptr;
        }

        if ( !_cache )
            invalidate();

        return _cache.get();
    }

    static void remember( Cache &cache, u64 bucket, CacheEntry entry )
    {
        auto &old = cache.entries[ bucket ];
        if ( old.index.valid() )
        {
            if ( !old.index.identical( entry.index ) )
                cache.complete = false;
        }
        else
            ++cache.size;

        cache.has_symbolic |= !entry.concrete;
        old = std::move( entry );
    }

    static void forget_symbolic( Cache &cache )
    {
        if ( !cache.has_symbolic )
            return;

        for ( auto &entry : cache.entries )
        {
            if ( entry.index.valid() && !entry.concrete )
            {
                entry = {};
                --cache.size;
            }
        }

        cache.has_symbolic = false;
    }

    void invalidate()
    {
        _cache.reset();
        _pristine = false;
    }

    void publish( Expr bytes, Expr initialized )
    {
        _bytes = std::move( bytes );
        _initialized = std::move( initialized );
        _pristine = false;
    }

    u64 small_limit() const
    {
        return std::max< u64 >( 16, _cache ? _cache->size : 0 );
    }

    opt< ConcreteRange > small_range( const Expr &start, const Expr &length,
        u64 limit ) const
    {
        const auto address = start.numeral_u64();
        const auto count = length.numeral_u64();
        if ( !address || !count || *count > limit )
            return {};

        const auto bits = _bytes.sort().index_width();
        const auto maximum = std::numeric_limits< u64 >::max()
            >> ( bits < 64 ? 64 - bits : 0 );
        if ( *address > maximum || ( *count && *count - 1 > maximum - *address ) )
            return {};

        return ConcreteRange{ *address, *count };
    }

    bool cached_range( ConcreteRange range ) const
    {
        if ( !_cache )
            return false;

        for ( u64 i = 0; i < range.length; ++i )
        {
            const auto at = index( range.start + i );
            const auto idx = ( range.start + i ) % cache_size;
            const auto &entry = _cache->entries[ idx ];
            if ( !entry.index.valid() || !entry.index.identical( at ) )
                return false;
        }

        return true;
    }

    void check_index( const Expr &index ) const
    {
        ASSERT( index.valid() && &index.ctx() == &_bytes.ctx() );
        ASSERT( index.is_bv() && index.width() == _bytes.sort().index_width() );
    }

    void check_range( const Expr &start, const Expr &length ) const
    {
        check_index( start );
        ASSERT( length.valid() && &length.ctx() == &_bytes.ctx() && length.is_bv() );
    }

    void check_byte( const StorageByte &byte ) const
    {
        ASSERT( byte.value.valid() && &byte.value.ctx() == &_bytes.ctx() );
        ASSERT( byte.value.is_bv() && byte.value.width() == 8 );
        ASSERT( byte.initialized.valid() && &byte.initialized.ctx() == &_bytes.ctx() );
        ASSERT( byte.initialized.is_bool() );
    }

    Expr index( u64 address ) const
    {
        return _bytes.ctx().bv_val( address, _bytes.sort().index_width() );
    }

    Expr make_array( Expr::Context &ctx, u32 ptr_bits, Expr value )
    {
        return ctx.const_array( ctx.bv_sort( ptr_bits ), std::move( value ) );
    }
};

} // namespace sala::sym::mem
