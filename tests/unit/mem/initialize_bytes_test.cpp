#include "mem/fixture/initialize_bytes.hpp"
#include "fixture/combinations.hpp"

#include <algorithm>


namespace sala::sym::test
{

SYMSALA_TEST( byte_initialization_preserves_surroundings_and_forked_snapshots )
{
    const std::array sizes = { 0u, 1u, 17u, 257u };
    const std::array backings = { mem::ByteStorageKind::Pages,
        mem::ByteStorageKind::Objects, mem::ByteStorageKind::Array };

    for_subtests( combinations( pointer_widths, sizes, backings ),
        [ & ]( const u32 bits, const u32 size, const mem::ByteStorageKind backing )
    {
        InitializeBytesFixture f( bits );
        const auto address = f.allocate( size + 2, mem::StorageDuration::Global,
            mem::InitialContents::Uninitialized );
        f.backing( backing, address, size + 2 );
        const auto original = f.state;
        const auto bytes = f.pattern( size );
        const auto destination = f.offset( address, 1 );

        f.initialize( destination, bytes );

        f.check_bytes( f.state, destination, bytes );
        f.check_uninitialized( f.state, address, 1 );
        f.check_uninitialized( f.state, f.offset( address, size + 1 ), 1 );
        f.check_uninitialized( original, address, size + 2 );
    } );
}

SYMSALA_TEST( byte_initialization_handles_large_page_backed_ranges )
{
    const std::array sizes = { 65535u, 65536u, 65537u };

    for_subtests( combinations( pointer_widths, sizes ),
        [ & ]( const u32 bits, const u32 size )
    {
        InitializeBytesFixture f( bits );
        const auto address = f.allocate( size, mem::StorageDuration::Global,
            mem::InitialContents::Uninitialized );
        const auto original = f.state;
        const auto bytes = f.pattern( size );

        f.initialize( address, bytes );

        f.check_bytes( f.state, address, bytes );
        f.check_uninitialized( original, address, size );
        SYMSALA_CHECK( f.storage().is_pages() );
    } );
}

SYMSALA_TEST( byte_initialization_does_not_retain_the_input_buffer )
{
    const std::array< u8, 4 > expected = { 0, 0x80, 0xff, 0x5a };

    for_subtests( combinations( pointer_widths ), [ & ]( const u32 bits )
    {
        InitializeBytesFixture f( bits );
        const auto address = f.allocate( expected.size() );
        {
            std::vector< u8 > bytes( expected.begin(), expected.end() );
            f.initialize( address, bytes );
            std::fill( bytes.begin(), bytes.end(), 0x11 );
        }

        f.check_bytes( f.state, address, expected );
    } );
}

SYMSALA_TEST( byte_initialization_checks_the_whole_range_before_mutation )
{
    using Destination = InitializeBytesFixture::Destination;
    using Case = InitializeBytesFixture::FaultCase;
    const std::array faults = {
        Case{ "null", Destination::Null, mem::FaultKind::InvalidAccess },
        Case{ "outside", Destination::Outside, mem::FaultKind::InvalidAccess },
        Case{ "crossing", Destination::Crossing, mem::FaultKind::OutOfBounds },
        Case{ "readonly", Destination::ReadOnly, mem::FaultKind::PermissionDenied },
        Case{ "freed", Destination::Freed, mem::FaultKind::UseAfterLifetime },
        Case{ "retired", Destination::Retired, mem::FaultKind::UseAfterLifetime },
        Case{ "empty object", Destination::EmptyObject, mem::FaultKind::InvalidAccess }
    };
    const std::array< u8, 2 > bytes = { 0x5a, 0xff };
    const std::array< u8, 4 > zeros{};

    for_subtests( combinations( pointer_widths, faults ),
        [ & ]( const u32 bits, const Case &fault )
    {
        InitializeBytesFixture f( bits );
        const auto address = f.allocate( 4 );
        const auto neighbor = f.allocate( 4 );
        const auto destination = f.destination( fault.destination, address );
        const auto original = f.state;

        const auto step = f.memory.initialize_bytes(
            std::move( f.state ), destination, bytes );

        f.check_fault( { .step = step, .expected = fault.expected } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &f.data( std::as_const( f.state ) ),
            .expected = &f.data( original )
        } );
        f.check_bytes( f.state, address, zeros );
        f.check_bytes( f.state, neighbor, zeros );
    } );
}

SYMSALA_TEST( byte_initialization_does_not_wrap_the_target_address_space )
{
    const std::array sizes = { 1u, 2u };

    for_subtests( combinations( pointer_widths, sizes ),
        [ & ]( const u32 bits, const u32 size )
    {
        InitializeBytesFixture f( bits );
        f.allocate( f.memory.layout().max() - 1, mem::StorageDuration::Global,
            mem::InitialContents::Uninitialized );
        const auto address = f.allocate( 1, mem::StorageDuration::Global,
            mem::InitialContents::Uninitialized );
        const auto original = f.state;
        const auto bytes = f.pattern( size );
        auto step = f.memory.initialize_bytes( f.memory.fork( f.state ), address, bytes );

        if ( size == 1 )
        {
            f.accept( f.state, std::move( step ) );
            f.check_bytes( f.state, address, bytes );
        }
        else
        {
            f.check_fault( { .step = step, .expected = mem::FaultKind::OutOfBounds } );
            f.check_uninitialized( f.state, address, 1 );
        }

        f.check_uninitialized( original, address, 1 );
    } );
}

SYMSALA_TEST( empty_byte_initialization_does_not_access_or_detach_storage )
{
    using Destination = InitializeBytesFixture::Destination;
    const std::array destinations = { Destination::Live, Destination::Null,
        Destination::Outside, Destination::Crossing, Destination::ReadOnly,
        Destination::Freed, Destination::Retired, Destination::EmptyObject,
        Destination::Symbolic };

    for_subtests( combinations( pointer_widths, destinations ),
        [ & ]( const u32 bits, const Destination kind )
    {
        InitializeBytesFixture f( bits );
        const auto address = f.allocate( 4 );
        const auto destination = f.destination( kind, address );
        const auto original = f.state;
        auto step = f.memory.initialize_bytes( f.memory.fork( f.state ), destination, {} );

        f.accept( f.state, std::move( step ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = &f.data( std::as_const( f.state ) ),
            .expected = &f.data( original )
        } );
    } );
}

SYMSALA_TEST( byte_initialization_rejects_nonconcrete_or_wrong_sort_setup )
{
    const std::array kinds = { 0u, 1u, 2u, 3u };
    const std::array< u8, 1 > bytes = { 0x5a };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( const u32 bits, const u32 kind )
    {
        InitializeBytesFixture f( bits );
        const auto address = f.allocate( 1 );
        const std::array destinations = { f.ctx.TRUE,
            f.ctx.bv_zero( bits == 32 ? 64 : 32 ), f.symbolic_pointer(), address };
        if ( kind == 3 )
            f.allocator().promote( f.ctx, f.memory.layout() );
        const auto original = f.state;

        const auto step = f.memory.initialize_bytes(
            std::move( f.state ), destinations[ kind ], bytes );

        f.check_incomplete( { .step = step } );
        SYMSALA_CHECK_EQUAL( {
            .actual = &f.data( std::as_const( f.state ) ),
            .expected = &f.data( original )
        } );
    } );
}

SYMSALA_TEST( byte_initialization_rejects_invalid_and_foreign_context_pointers )
{
    const std::array kinds = { 0u, 1u };
    const std::array< u8, 1 > bytes = { 0x5a };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( const u32 bits, const u32 kind )
    {
        InitializeBytesFixture f( bits );
        smt::Context other( smt::ProviderKind::Z3 );
        const std::array destinations = { Expr{}, other.terms().bv_zero( bits ) };

        SYMSALA_CHECK_THROWS_AS( exc::Assert,
            f.memory.initialize_bytes( f.memory.fork( f.state ),
                destinations[ kind ], bytes ) );
    } );
}

} // namespace sala::sym::test
