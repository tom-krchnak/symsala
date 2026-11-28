#pragma once

#include "core/layout.hpp"
#include "mem/storage/array.hpp"
#include "mem/storage/pages.hpp"

#include <variant>


namespace sala::sym::mem
{

enum class ByteStorageKind
{
    Pages,
    Array,
};

struct ByteStorage
{
    using Byte = SparsePageStorage::Byte;

    ByteStorage( Expr::Context &ctx, TargetLayout layout )
        : _ctx( &ctx )
        , _layout( layout )
    {}

    [[nodiscard]] ByteStorageKind kind() const
    {
        if ( is_pages() )
            return ByteStorageKind::Pages;
        if ( is_array() )
            return ByteStorageKind::Array;

        UNREACHABLE();
    }

    [[nodiscard]] bool is_pages() const
    {
        return std::holds_alternative< SparsePageStorage >( _storage );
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

    void promote()
    {
        if ( !is_pages() )
            return;

        ArrayStorage candidate( *_ctx, _layout.ptr_bits );
        pages().for_each_populated(
            [ & ]( u64 address, const Byte &byte )
            {
                candidate.write( index( address ), describe( byte ) );
            } );

        _storage = std::move( candidate );
    }

    opt< u64 > read_native( u64 address, u32 bytes ) const
    {
        check_address( address );
        ASSERT( bytes > 0 && bytes <= 8 );
        ASSERT( bytes - 1 <= _layout.max() - address );

        if ( !is_pages() || _layout.byte_order != ByteOrder::Little )
            return {};

        u64 value = 0;
        for ( u32 i = 0; i < bytes; ++i )
        {
            const auto &byte = pages().read( address + i );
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
            case ByteStorageKind::Pages:
                return describe( pages().read( address ) );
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
            case ByteStorageKind::Pages:
                pages().write( address ) = std::move( byte );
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

        switch ( kind() )
        {
            case ByteStorageKind::Pages:
                pages().copy( destination, source, length );
                return;
            case ByteStorageKind::Array:
                array().copy( destination, source, length );
                return;
        }

        UNREACHABLE();
    }

private:

    Expr::Context *_ctx;

    TargetLayout _layout;
    std::variant< SparsePageStorage, ArrayStorage > _storage;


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
