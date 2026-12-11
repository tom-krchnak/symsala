#pragma once

#include "mem/fixture/memory.hpp"

#include <vector>


namespace sala::sym::test
{

struct InitializeBytesFixture : MemoryFixture
{
    using MemoryFixture::MemoryFixture;

    enum class Destination
    {
        Live,
        Null,
        Outside,
        Crossing,
        ReadOnly,
        Freed,
        Retired,
        EmptyObject,
        Symbolic,
    };

    struct FaultCase
    {
        const char *name;
        Destination destination;
        mem::FaultKind expected;
    };

    static std::vector< u8 > pattern( u32 size )
    {
        std::vector< u8 > bytes( size );
        for ( u32 i = 0; i < size; ++i )
            bytes[ i ] = static_cast< u8 >( 19 + 43 * i );

        return bytes;
    }

    void initialize( const Expr &address, view< u8 > bytes )
    {
        accept( state, memory.initialize_bytes(
            memory.fork( state ), address, bytes ) );
    }

    void backing( mem::ByteStorageKind kind, const Expr &address, u64 size )
    {
        if ( kind == mem::ByteStorageKind::Array )
            storage().promote();
        else if ( kind == mem::ByteStorageKind::Objects )
        {
            const auto range = mem::ObjectRange::find( allocator(), address,
                size, mem::AccessKind::Write, {} );
            SYMSALA_CHECK( range.has_value() );
            storage().localize( *range );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = storage().kind(),
            .expected = kind
        } );
    }

    Expr destination( Destination kind, const Expr &base )
    {
        switch ( kind )
        {
            case Destination::Live:
                return base;
            case Destination::Null:
                return pointer( 0 );
            case Destination::Outside:
                return pointer( memory.layout().max() );
            case Destination::Crossing:
                return offset( base, 3 );
            case Destination::ReadOnly:
                return allocate_with_permissions( 4, { .write = false } );
            case Destination::Freed:
                deallocate( base );
                return base;
            case Destination::Retired:
            {
                const auto address = allocate_stack( 4, 7 );
                retire_scope( 7 );
                return address;
            }
            case Destination::EmptyObject:
                return allocate( 0 );
            case Destination::Symbolic:
                return symbolic_pointer( "initialization_address" );
        }

        UNREACHABLE();
    }

    void check_bytes( const mem::State &snapshot,
        const Expr &address, view< u8 > expected ) const
    {
        const auto base = address.simplify().numeral_u64();
        SYMSALA_CHECK( base.has_value() );
        const auto &bytes = MemoryInspection::storage( snapshot );

        for ( u64 i = 0; i < expected.size(); ++i )
        {
            const auto cell = bytes.read( *base + i );
            SYMSALA_CHECK( cell.initialized.is_true() );
            SYMSALA_CHECK_EQUAL( {
                .actual = cell.value.numeral_u64(),
                .expected = expected[ i ]
            } );
        }
    }

    void check_uninitialized( const mem::State &snapshot,
        const Expr &address, u64 size ) const
    {
        const auto base = address.simplify().numeral_u64();
        SYMSALA_CHECK( base.has_value() );
        const auto &bytes = MemoryInspection::storage( snapshot );

        for ( u64 i = 0; i < size; ++i )
            SYMSALA_CHECK( bytes.read( *base + i ).initialized.is_false() );
    }
};

} // namespace sala::sym::test
