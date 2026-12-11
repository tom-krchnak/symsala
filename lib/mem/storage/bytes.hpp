#pragma once

#include "core/layout.hpp"
#include "mem/object_range.hpp"
#include "mem/storage/array.hpp"
#include "mem/storage/pages.hpp"

#include <map>
#include <variant>


namespace sala::sym::mem
{

enum class ByteStorageKind
{
    Pages,
    Objects,
    Array,
};

struct ByteStorage
{
    // Larger per-byte updates use compact array range operations instead.
    static constexpr u64 max_concrete_bytes = 65536;


    using Byte = SparsePageStorage::Byte;

    ByteStorage( Expr::Context &ctx, TargetLayout layout )
        : _ctx( &ctx )
        , _layout( layout )
    {}

    [[nodiscard]] ByteStorageKind kind() const
    {
        if ( _objects )
            return ByteStorageKind::Objects;
        if ( is_pages() )
            return ByteStorageKind::Pages;
        if ( is_array() )
            return ByteStorageKind::Array;

        UNREACHABLE();
    }

    [[nodiscard]] bool is_pages() const
    {
        return !_objects && std::holds_alternative< SparsePageStorage >( _storage );
    }

    [[nodiscard]] bool is_array() const
    {
        return std::holds_alternative< ArrayStorage >( _storage );
    }

    SparsePageStorage &pages()
    {
        ASSERT( is_pages(), "byte storage does not contain sparse pages" );
        return std::get< SparsePageStorage >( _storage );
    }

    const SparsePageStorage &pages() const
    {
        ASSERT( is_pages(), "byte storage does not contain sparse pages" );
        return std::get< SparsePageStorage >( _storage );
    }

    ArrayStorage &array()
    {
        ASSERT( is_array(), "byte storage does not contain arrays" );
        return std::get< ArrayStorage >( _storage );
    }

    const ArrayStorage &array() const
    {
        ASSERT( is_array(), "byte storage does not contain arrays" );
        return std::get< ArrayStorage >( _storage );
    }

    void localize( const ObjectRange &region );
    StorageByte read_local( const ObjectRange &region, u64 lane ) const;
    void write_local( const ObjectRange &region, u64 lane, const StorageByte &byte );
    void promote();

    bool initialized_on_pages( u64 base, u64 size ) const;

    opt< u64 > read_native( u64 address, u32 bytes ) const
    {
        check_address( address );
        ASSERT( bytes > 0 && bytes <= 8 );
        ASSERT( bytes - 1 <= _layout.max() - address );

        const bool cannot_read_native = is_array()
            || _layout.byte_order != ByteOrder::Little
            || ( _objects && overlaps_object( address, bytes ) );
        if ( cannot_read_native )
            return {};

        u64 value = 0;
        for ( u32 i = 0; i < bytes; ++i )
        {
            const auto &byte = sparse().read( address + i );
            if ( !byte.is_concrete() )
                return {};

            value |= u64( byte.concrete() ) << ( i * 8 );
        }

        return value;
    }

    StorageByte read( u64 address ) const
    {
        check_address( address );
        switch ( kind() )
        {
            case ByteStorageKind::Objects:
                if ( const auto *object = object_at( address ) )
                    return object->cells.read( index( address - object->base ) );
                [[fallthrough]];
            case ByteStorageKind::Pages:
                return describe( sparse().read( address ) );
            case ByteStorageKind::Array:
                return array().read( index( address ) );
        }

        UNREACHABLE();
    }

    StorageByte read( const Expr &address )
    {
        check_index( address );
        const auto simplified = address.simplify();
        if ( const auto concrete = simplified.numeral_u64() )
            return read( *concrete );

        promote();
        return array().read( simplified );
    }

    void write( u64 address, Byte byte )
    {
        check_address( address );
        if ( byte.is_symbolic() )
            check_byte( { byte.symbolic(), _ctx->bool_val( true ) } );

        switch ( kind() )
        {
            case ByteStorageKind::Objects:
                if ( const auto *object = object_at( address ) )
                {
                    const auto base = object->base;
                    writable_objects().at( base ).cells.write(
                        index( address - base ), describe( byte ) );
                    return;
                }
                [[fallthrough]];
            case ByteStorageKind::Pages:
                sparse().write( address, std::move( byte ) );
                return;
            case ByteStorageKind::Array:
                array().write( index( address ), describe( byte ) );
                return;
        }

        UNREACHABLE();
    }

    void write( const Expr &address, const StorageByte &byte )
    {
        check_index( address );
        check_byte( byte );
        const auto simplified = address.simplify();
        const auto initialized = byte.initialized.simplify();

        if ( const auto concrete = simplified.numeral_u64();
            concrete && ( initialized.is_true() || initialized.is_false() ) )
        {
            if ( initialized.is_false() )
                write( *concrete, Byte{} );
            else if ( const auto native = byte.value.simplify().numeral_u64() )
                write( *concrete, static_cast< u8 >( *native ) );
            else
                write( *concrete, byte.value );

            return;
        }

        if ( const auto address = simplified.numeral_u64(); address && _objects )
        {
            if ( const auto *object = object_at( *address ) )
            {
                const auto base = object->base;
                writable_objects().at( base ).cells.write(
                    index( *address - base ), byte );
                return;
            }
        }

        promote();
        array().write( simplified, byte );
    }

    void copy( u64 destination, u64 source, u64 length )
    {
        if ( length == 0 )
            return;

        check_address( destination );
        check_address( source );
        ASSERT( length - 1 <= _layout.max() - destination );
        ASSERT( length - 1 <= _layout.max() - source );

        if ( destination == source )
            return;

        const auto page_size = SparsePageStorage::page_size;
        if ( length > max_concrete_bytes
                && destination % page_size != source % page_size )
        {
            promote();
            array().copy( destination, source, length );
            return;
        }

        switch ( kind() )
        {
            case ByteStorageKind::Objects:
                if ( overlaps_object( destination, length )
                        || overlaps_object( source, length ) )
                {
                    promote();
                    array().copy( destination, source, length );
                    return;
                }
                [[fallthrough]];
            case ByteStorageKind::Pages:
                sparse().copy( destination, source, length );
                return;
            case ByteStorageKind::Array:
                array().copy( destination, source, length );
                return;
        }

        UNREACHABLE();
    }

private:

    struct Object
    {
        u64 base, size;
        ArrayStorage cells;
    };

    using ObjectMap = std::map< u64, Object >;

    ObjectMap &writable_objects();
    const Object *object_at( u64 address ) const;
    bool overlaps_object( u64 base, u64 length ) const;

    SparsePageStorage &sparse()
    {
        return std::get< SparsePageStorage >( _storage );
    }

    const SparsePageStorage &sparse() const
    {
        return std::get< SparsePageStorage >( _storage );
    }

    Expr::Context *_ctx;

    TargetLayout _layout;
    std::variant< SparsePageStorage, ArrayStorage > _storage;

    ref< ObjectMap > _objects;


    void check_address( u64 address ) const
    {
        ASSERT( address <= _layout.max(), "storage address exceeds pointer width" );
    }

    void check_index( const Expr &address ) const
    {
        ASSERT( address.valid() && &address.ctx() == _ctx );
        ASSERT( address.is_bv() && address.width() == _layout.ptr_bits );
    }

    void check_byte( const StorageByte &byte ) const
    {
        ASSERT( byte.value.valid() && &byte.value.ctx() == _ctx );
        ASSERT( byte.value.is_bv() && byte.value.width() == 8 );
        ASSERT( byte.initialized.valid() && &byte.initialized.ctx() == _ctx );
        ASSERT( byte.initialized.is_bool() );
    }

    Expr index( u64 address ) const
    {
        check_address( address );
        return _ctx->bv_val( address, _layout.ptr_bits );
    }

    StorageByte describe( const Byte &byte ) const
    {
        switch ( byte.kind() )
        {
            case ByteKind::Empty:
                return { _ctx->bv_zero( 8 ), _ctx->bool_val( false ) };
            case ByteKind::Concrete:
                return { _ctx->bv_val( byte.concrete(), 8 ), _ctx->bool_val( true ) };
            case ByteKind::Symbolic:
                return { byte.symbolic(), _ctx->bool_val( true ) };
        }

        UNREACHABLE();
    }
};

} // namespace sala::sym::mem
