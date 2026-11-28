#include "framework.hpp"
#include "fixture/combinations.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory.hpp"

#include <memory>
#include <type_traits>

namespace sala::sym::test
{

SYMSALA_TEST( outcome_accessors )
{
    using Outcome = mem::Outcome< u64, Expr >;

    MemoryFixture f( 64 );

    Outcome success{ f.ctx.bool_val( true ),
        mem::Success< u64, Expr >{ 7, f.ctx.bv_val( 42, 32 ) } };

    SYMSALA_CHECK( success.is_success() );
    SYMSALA_CHECK( !success.is_error() );
    SYMSALA_CHECK( !success.is_fault() );
    SYMSALA_CHECK( !success.is_incomplete() );

    success.state() = 8;
    success.value() = f.ctx.bv_val( 43, 32 );
    const auto &read_success = success;

    SYMSALA_CHECK_EQUAL( {
        .actual = read_success.state(),
        .expected = 8u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = read_success.value().numeral_u64(),
        .expected = 43u,
    } );
    SYMSALA_CHECK_TYPE( const Expr &, read_success.value() );
    SYMSALA_CHECK_TYPE( const u64 &, read_success.state() );

    Outcome fault{ f.ctx.bool_val( true ), mem::OutOfBounds( "invalid range" ) };

    SYMSALA_CHECK( !fault.is_success() );
    SYMSALA_CHECK( fault.is_error() );
    SYMSALA_CHECK( fault.is_fault() );
    SYMSALA_CHECK( !fault.is_incomplete() );
    SYMSALA_CHECK_TYPE( const mem::Fault &, fault.fault() );
    SYMSALA_CHECK_TYPE( const mem::Error &, fault.error() );
    SYMSALA_CHECK_TYPE( const mem::Fault &, fault.error().fault() );

    const auto &read_fault = fault;

    SYMSALA_CHECK_EQUAL( {
        .actual = read_fault.fault().kind,
        .expected = mem::FaultKind::OutOfBounds,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = read_fault.error().reason(),
        .expected = "invalid range",
    } );
    SYMSALA_CHECK_TYPE( const mem::Fault &, read_fault.fault() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        read_fault.incomplete() );

    Outcome incomplete{ f.ctx.bool_val( false ), mem::ResourceLimit( "budget" ) };

    SYMSALA_CHECK( !incomplete.is_success() );
    SYMSALA_CHECK( incomplete.is_error() );
    SYMSALA_CHECK( !incomplete.is_fault() );
    SYMSALA_CHECK( incomplete.is_incomplete() );
    SYMSALA_CHECK_TYPE( const mem::Incomplete &,
        incomplete.incomplete() );
    SYMSALA_CHECK_TYPE( const mem::Incomplete &,
        incomplete.error().incomplete() );

    const auto &read_incomplete = incomplete;

    SYMSALA_CHECK_EQUAL( {
        .actual = read_incomplete.incomplete().kind,
        .expected = mem::IncompleteKind::ResourceLimit,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = read_incomplete.error().reason(),
        .expected = "budget",
    } );
    SYMSALA_CHECK( read_incomplete.guard.is_false() );
    SYMSALA_CHECK_TYPE( const mem::Incomplete &,
        read_incomplete.incomplete() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        read_incomplete.fault() );
}

SYMSALA_TEST( named_step_checks )
{
    using Step = mem::Memory::Step< Unit >;

    MemoryFixture f( 64 );

    const auto check_step_values = [ & ]< typename T >()
    {
        using Step = mem::Memory::Step< T >;
        const MemoryFixture::FaultCheck fault
        {
            .step = Step::out_of_bounds( f.ctx.TRUE, "temporary fault" ),
            .expected = mem::FaultKind::OutOfBounds,
        };
        const MemoryFixture::IncompleteCheck incomplete
        {
            .step = Step::resource_limit( f.ctx.TRUE, "temporary incomplete" ),
            .expected = mem::IncompleteKind::ResourceLimit,
        };

        f.check_fault( fault );
        f.check_incomplete( incomplete );

        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            f.check_fault( {
                .step = Step::out_of_bounds( f.ctx.TRUE, "wrong kind" ),
                .expected = mem::FaultKind::InvalidAccess,
            } ) );
        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            f.check_fault( {
                .step = Step::out_of_bounds( f.ctx.FALSE, "disabled fault" ),
                .expected = mem::FaultKind::OutOfBounds,
            } ) );
        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            f.check_fault( {
                .step = Step::resource_limit( f.ctx.TRUE, "not a fault" ),
                .expected = mem::FaultKind::OutOfBounds,
            } ) );
        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            f.check_incomplete( {
                .step = Step::out_of_bounds( f.ctx.TRUE, "not incomplete" ),
                .expected = mem::IncompleteKind::ResourceLimit,
            } ) );

        auto alternatives = Step::out_of_bounds( f.ctx.TRUE, "first" );
        alternatives.add( Step::invalid_access( f.ctx.FALSE, "second" ) );

        SYMSALA_CHECK_THROWS_AS( std::runtime_error,
            f.check_fault( {
                .step = alternatives,
                .expected = mem::FaultKind::OutOfBounds,
            } ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = alternatives.size(),
            .expected = 2u,
        } );
    };

    check_step_values.template operator()< Unit >();
    check_step_values.template operator()< Expr >();
    check_step_values.template operator()< mem::Allocation >();

    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        f.check_fault( {
            .step = Step::success( f.ctx.TRUE, f.memory.fork( f.state ), Unit{} ),
            .expected = mem::FaultKind::OutOfBounds,
        } ) );
}

SYMSALA_TEST( move_only_outcomes )
{
    using Pointer = std::unique_ptr< u64 >;
    using Outcome = mem::Outcome< Pointer, Pointer >;

    MemoryFixture f( 64 );

    Outcome outcome{ f.ctx.bool_val( true ), mem::Success< Pointer, Pointer >{
        std::make_unique< u64 >( 7 ), std::make_unique< u64 >( 42 ) } };

    auto moved = std::move( outcome );
    auto state = std::move( moved.state() );
    auto value = std::move( moved.value() );

    SYMSALA_CHECK_EQUAL( {
        .actual = *state,
        .expected = 7u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = *value,
        .expected = 42u,
    } );
}

SYMSALA_TEST( error_guards )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        using Step = mem::Memory::Step< Unit >;

        MemoryFixture f( bits );

        const auto incomplete = Step::incomplete(
            f.ctx.bool_val( true ), "not implemented" );
        const auto fault = Step::invalid_access(
            f.ctx.bool_val( true ), "invalid address" );
        const auto disabled = Step::incomplete(
            f.ctx.bool_val( false ), "disabled outcome" );

        f.check_incomplete( {
            .step = incomplete,
            .expected = mem::IncompleteKind::Unsupported,
        } );
        f.check_fault( {
            .step = fault,
            .expected = mem::FaultKind::InvalidAccess,
        } );
        SYMSALA_CHECK( disabled.first.guard.is_false() );
        SYMSALA_CHECK_EQUAL( {
            .actual = disabled.first.incomplete().reason,
            .expected = "disabled outcome",
        } );
    } );
}

SYMSALA_TEST( step_error_factories )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        using Step = mem::Memory::Step< Unit >;

        MemoryFixture f( bits );

        for ( const auto &[ factory, kind ] : {
            std::pair{ &Step::invalid_access, mem::FaultKind::InvalidAccess },
            std::pair{ &Step::out_of_bounds, mem::FaultKind::OutOfBounds },
            std::pair{ &Step::uninitialized, mem::FaultKind::Uninitialized },
            std::pair{ &Step::invalid_free, mem::FaultKind::InvalidFree },
            std::pair{ &Step::use_after_lifetime, mem::FaultKind::UseAfterLifetime },
            std::pair{ &Step::permission_denied, mem::FaultKind::PermissionDenied },
            std::pair{ &Step::misaligned, mem::FaultKind::Misaligned },
            std::pair{ &Step::overlapping_copy, mem::FaultKind::OverlappingCopy } } )
        {
            const auto step = factory( f.ctx.bool_val( true ), "fault reason" );

            f.check_fault( {
                .step = step,
                .expected = kind,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = step.first.fault().reason,
                .expected = "fault reason",
            } );
        }

        for ( const auto &[ factory, kind ] : {
            std::pair{ &Step::incomplete, mem::IncompleteKind::Unsupported },
            std::pair{ &Step::enumeration_limit, mem::IncompleteKind::EnumerationLimit },
            std::pair{ &Step::solver_unknown, mem::IncompleteKind::SolverUnknown },
            std::pair{ &Step::solver_timeout, mem::IncompleteKind::SolverTimeout },
            std::pair{ &Step::solver_failure, mem::IncompleteKind::SolverFailure },
            std::pair{ &Step::resource_limit, mem::IncompleteKind::ResourceLimit } } )
        {
            const auto step = factory( f.ctx.bool_val( true ), "incomplete reason" );

            f.check_incomplete( {
                .step = step,
                .expected = kind,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = step.first.incomplete().reason,
                .expected = "incomplete reason",
            } );
        }
    } );
}

SYMSALA_TEST( cross_page_endianness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 300, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );

        SYMSALA_CHECK_EQUAL( {
            .actual = address.numeral_u64(),
            .expected = 1u,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( f.state ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        f.store( f.offset( address, 254 ), f.ctx.bv_val( 0x12345678, 32 ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 254 ), 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 254 ), 1 ).numeral_u64(),
            .expected = 0x78u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( f.offset( address, 257 ), 1 ).numeral_u64(),
            .expected = 0x12u,
        } );
    } );
}

SYMSALA_TEST( forked_writes )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 300, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto target = f.offset( address, 254 );
        f.store( target, f.ctx.bv_val( 0x12345678, 32 ) );
        auto child = f.memory.fork( f.state );

        MemoryFixture::accept( child, f.memory.store( std::move( child ),
            target, f.ctx.bv_val( 7, 32 ), f.store_spec( 4 ) ) );

        const auto value = MemoryFixture::accept( child,
            f.memory.load( std::move( child ), target, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 7u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( target, 4 ).numeral_u64(),
            .expected = 0x12345678u,
        } );

        const auto symbolic = f.ctx.fresh( "parent_value", f.ctx.bv_sort( 32 ) );
        f.store( address, symbolic );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = f.load( address, 4 ),
            .expected = symbolic,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( child ), address, f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );
    } );
}

SYMSALA_TEST( null_and_bounds )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 300 );
        const auto invalid_access_step = f.memory.load(
            std::move( f.state ), f.pointer( 0 ), f.load_spec( 4 ) );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        const auto out_of_bounds_step = f.memory.load( std::move( f.state ),
            f.offset( address, 299 ), f.load_spec( 4 ) );

        f.check_fault( {
            .step = out_of_bounds_step,
            .expected = mem::FaultKind::OutOfBounds,
        } );
    } );
}

SYMSALA_TEST( unallocated_symbolic_address )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto symbolic = f.symbolic_pointer( "address" );
        const auto invalid_access_step = f.memory.load(
            f.memory.fork( f.state ), symbolic, f.load_spec( 4 ) );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );

        const auto invalid_access_step_2 = f.memory.store( f.memory.fork( f.state ),
            symbolic, f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) );

        f.check_fault( {
            .step = invalid_access_step_2,
            .expected = mem::FaultKind::InvalidAccess,
        } );
    } );
}

SYMSALA_TEST( misalignment )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        auto load_spec = f.load_spec( 4 );
        auto store_spec = f.store_spec( 4 );
        load_spec.access.alignment = 4;
        store_spec.access.alignment = 4;

        const auto misaligned_step = f.memory.load(
            std::move( f.state ), address, load_spec );

        f.check_fault( {
            .step = misaligned_step,
            .expected = mem::FaultKind::Misaligned,
        } );

        const auto misaligned_step_2 = f.memory.store( std::move( f.state ),
            address, f.ctx.bv_val( 1, 32 ), store_spec );

        f.check_fault( {
            .step = misaligned_step_2,
            .expected = mem::FaultKind::Misaligned,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( unsupported_endianness )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        auto load_spec = f.load_spec( 4 );
        auto store_spec = f.store_spec( 4 );
        load_spec.access.byte_order = ByteOrder::Big;
        store_spec.access.byte_order = ByteOrder::Big;

        const auto unsupported_step = f.memory.load(
            std::move( f.state ), address, load_spec );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        const auto unsupported_step_2 = f.memory.store( std::move( f.state ),
            address, f.ctx.bv_val( 1, 32 ), store_spec );

        f.check_incomplete( {
            .step = unsupported_step_2,
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolic_load_enable )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        auto spec = f.load_spec( 4 );
        spec.enable = enable;
        spec.fallback = f.ctx.bv_val( 42, 32 );

        const auto value = MemoryFixture::accept( f.state,
            f.memory.load( std::move( f.state ), address, spec ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = value,
            .expected = ite( enable, f.ctx.bv_zero( 32 ), *spec.fallback ),
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( symbolic_store_enable )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        auto spec = f.store_spec( 4 );
        spec.enable = enable;

        auto step = f.memory.store( f.memory.fork( f.state ),
            address, f.ctx.bv_val( 7, 32 ), spec );

        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 2u,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = step[ 0 ].guard,
            .expected = enable,
        } );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = step[ 1 ].guard,
            .expected = !enable,
        } );

        auto &enabled = MemoryFixture::success( step, 0 );
        auto &disabled = MemoryFixture::success( step, 1 );
        const auto written = MemoryFixture::accept( enabled.state(),
            f.memory.load( std::move( enabled.state() ), address, f.load_spec( 4 ) ) );

        const auto unchanged = MemoryFixture::accept( disabled.state(),
            f.memory.load( std::move( disabled.state() ), address, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = written.numeral_u64(),
            .expected = 7u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = unchanged.numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( disabled_null_access )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        auto store_spec = f.store_spec( 4 );
        store_spec.enable = f.ctx.bool_val( false );
        MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ),
            f.pointer( 0 ), f.ctx.bv_val( 7, 32 ), store_spec ) );

        auto load_spec = f.load_spec( 4 );
        load_spec.enable = f.ctx.bool_val( false );
        load_spec.fallback = f.ctx.bv_val( 42, 32 );

        const auto value = MemoryFixture::accept( f.state,
            f.memory.load( std::move( f.state ), f.pointer( 0 ), load_spec ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 42u,
        } );
    } );
}

SYMSALA_TEST( low_bit_access )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 2 );
        auto load_spec = f.load_spec( 1 );
        auto store_spec = f.store_spec( 1 );
        load_spec.access.value_bits = 1;
        load_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
        store_spec.access.value_bits = 1;
        store_spec.access.sub_byte = mem::SubBytePolicy::LowBit;

        const std::array byte_cases = { 0xfeu, 0xffu };

        for_subtests( combinations( byte_cases ),
            [ & ]( const auto byte )
        {
            f.store( address, f.ctx.bv_val( byte, 8 ) );

            const auto value = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), address, load_spec ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = value.width(),
                .expected = 1u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = value.numeral_u64(),
                .expected = byte & 1,
            } );
        } );

        f.store( f.offset( address, 1 ), f.ctx.bv_val( 0xab, 8 ) );

        const std::array bit_cases = { 0u, 1u };

        for_subtests( combinations( bit_cases ),
            [ & ]( const auto bit )
        {
            MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ),
                address, f.ctx.bv_val( bit, 1 ), store_spec ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( address, 1 ).numeral_u64(),
                .expected = bit,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.load( f.offset( address, 1 ), 1 ).numeral_u64(),
                .expected = 0xabu,
            } );
        } );
    } );
}

SYMSALA_TEST( symbolic_low_bit_access )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 1, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto bit = f.ctx.fresh( "bit", f.ctx.bv_sort( 1 ) );
        const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );

        auto store_spec = f.store_spec( 1 );
        store_spec.access.value_bits = 1;
        store_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
        store_spec.enable = enable;

        auto step = f.memory.store( f.memory.fork( f.state ), address, bit, store_spec );
        auto &enabled = MemoryFixture::success( step, 0 );
        auto &disabled = MemoryFixture::success( step, 1 );

        const auto byte = MemoryFixture::accept( enabled.state(),
            f.memory.load( std::move( enabled.state() ), address, f.load_spec( 1 ) ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = byte,
            .expected = zext( bit, 7 ),
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( disabled.state() ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        const auto uninitialized_step_2 = f.memory.load(
            std::move( f.state ), address, f.load_spec( 1 ) );

        f.check_fault( {
            .step = uninitialized_step_2,
            .expected = mem::FaultKind::Uninitialized,
        } );

        auto load_spec = f.load_spec( 1 );
        load_spec.access.value_bits = 1;
        load_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
        load_spec.enable = enable;
        load_spec.fallback = f.ctx.bv_val( 0, 1 );

        const auto value = MemoryFixture::accept( enabled.state(),
            f.memory.load( std::move( enabled.state() ), address, load_spec ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = value,
            .expected = ite( enable, bit, *load_spec.fallback ),
        } );
    } );
}

SYMSALA_TEST( unsupported_sub_byte_layout )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 2 );
        auto load_spec = f.load_spec( 1 );
        auto store_spec = f.store_spec( 1 );

        const std::array width_cases = { 1u, 2u, 7u, 8u, 9u };
        const std::array policy_cases =
            {
                mem::SubBytePolicy::ByteMultiple,
                mem::SubBytePolicy::LowBit,
            };

        for_subtests( combinations( width_cases, policy_cases ),
            [ & ]( const auto width, const auto policy )
        {
            if ( ( width == 8 && policy == mem::SubBytePolicy::ByteMultiple )
                    || ( width == 1 && policy == mem::SubBytePolicy::LowBit ) )
                return;

            load_spec.access.value_bits = width;
            load_spec.access.sub_byte = policy;
            store_spec.access.value_bits = width;
            store_spec.access.sub_byte = policy;

            const auto unsupported_step = f.memory.load(
                std::move( f.state ), address, load_spec );

            f.check_incomplete( {
                .step = unsupported_step,
                .expected = mem::IncompleteKind::Unsupported,
            } );

            const auto unsupported_step_2 = f.memory.store( std::move( f.state ),
                address, f.ctx.bv_val( 1, width ), store_spec );

            f.check_incomplete( {
                .step = unsupported_step_2,
                .expected = mem::IncompleteKind::Unsupported,
            } );
        } );
        load_spec.access.value_bits = 1;
        load_spec.access.byte_extent = 2;
        load_spec.access.sub_byte = mem::SubBytePolicy::LowBit;

        const auto unsupported_step_3 = f.memory.load(
            std::move( f.state ), address, load_spec );

        f.check_incomplete( {
            .step = unsupported_step_3,
            .expected = mem::IncompleteKind::Unsupported,
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 2 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( empty_access )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 1 );
        auto load_spec = f.load_spec( 1 );
        auto store_spec = f.store_spec( 1 );

        const std::array empty_width_cases = { false, true };

        for_subtests( combinations( empty_width_cases ),
            [ & ]( const auto empty_width )
        {
            load_spec.access.value_bits = empty_width ? 0 : 8;
            load_spec.access.byte_extent = empty_width ? 1 : 0;
            store_spec.access = load_spec.access;
            store_spec.access.kind = mem::AccessKind::Write;

            const auto invalid_access_step = f.memory.load(
                std::move( f.state ), address, load_spec );

            f.check_fault( {
                .step = invalid_access_step,
                .expected = mem::FaultKind::InvalidAccess,
            } );

            const auto invalid_access_step_2 = f.memory.store( std::move( f.state ),
                address, f.ctx.bv_val( 1, 8 ), store_spec );

            f.check_fault( {
                .step = invalid_access_step_2,
                .expected = mem::FaultKind::InvalidAccess,
            } );
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 1 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( conditional_store_initialization )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 300, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto target = f.offset( address, 254 );
        const auto marker = f.offset( target, 1 );
        f.store( marker, f.ctx.bv_val( 0x5a, 8 ) );

        auto spec = f.store_spec( 4 );
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        auto step = f.memory.store( f.memory.fork( f.state ), target,
            f.ctx.bv_val( 0x12345678, 32 ), spec );
        auto &enabled = MemoryFixture::success( step, 0 );
        auto &disabled = MemoryFixture::success( step, 1 );

        const auto value = MemoryFixture::accept( enabled.state(),
            f.memory.load( std::move( enabled.state() ), target, f.load_spec( 4 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 0x12345678u,
        } );

        const auto uninitialized_step = f.memory.load(
            std::move( disabled.state() ), target, f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step,
            .expected = mem::FaultKind::Uninitialized,
        } );

        MemoryFixture::accept( enabled.state(), f.memory.store( std::move( enabled.state() ),
            marker, f.ctx.bv_val( 0xcc, 8 ), f.store_spec( 1 ) ) );

        const auto unchanged = MemoryFixture::accept( disabled.state(),
            f.memory.load( std::move( disabled.state() ), marker, f.load_spec( 1 ) ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = unchanged.numeral_u64(),
            .expected = 0x5au,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( marker, 1 ).numeral_u64(),
            .expected = 0x5au,
        } );

        const auto uninitialized_step_2 = f.memory.load(
            std::move( f.state ), target, f.load_spec( 4 ) );

        f.check_fault( {
            .step = uninitialized_step_2,
            .expected = mem::FaultKind::Uninitialized,
        } );
    } );
}

SYMSALA_TEST( conditional_load_faults )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        const auto uninitialized = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto retired = f.allocate( 4 );
        const auto empty = f.allocate( 0 );
        f.deallocate( retired );

        const auto unreadable = f.allocate_with_permissions( 4, { .read = false } );
        auto spec = f.load_spec( 4 );
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        spec.fallback = f.ctx.bv_val( 42, 32 );

        const auto check = [ & ]( const Expr &pointer, mem::FaultKind kind )
        {
            auto step = f.memory.load( f.memory.fork( f.state ), pointer, spec );

            SYMSALA_CHECK_EQUAL( {
                .actual = step.size(),
                .expected = 2u,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = step[ 0 ].guard,
                .expected = spec.enable,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = step[ 1 ].guard,
                .expected = !spec.enable,
            } );

            SYMSALA_CHECK( !step[ 0 ].is_success() );

            SYMSALA_CHECK_EQUAL( {
                .actual = step[ 0 ].fault().kind,
                .expected = kind,
            } );

            auto &disabled = MemoryFixture::success( step, 1 );

            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = disabled.value(),
                .expected = *spec.fallback,
            } );

            const auto value = MemoryFixture::accept( disabled.state(),
                f.memory.load( std::move( disabled.state() ), address, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = value.numeral_u64(),
                .expected = 0u,
            } );
        };

        check( f.pointer( 0 ), mem::FaultKind::InvalidAccess );
        check( empty, mem::FaultKind::InvalidAccess );
        check( f.offset( address, 7 ), mem::FaultKind::OutOfBounds );
        check( uninitialized, mem::FaultKind::Uninitialized );
        check( retired, mem::FaultKind::UseAfterLifetime );
        check( unreadable, mem::FaultKind::PermissionDenied );

        spec.access.alignment = 8;
        check( address, mem::FaultKind::Misaligned );

        spec.access.alignment = 1;
        spec.access.byte_extent = 0;
        check( address, mem::FaultKind::InvalidAccess );

        spec.access.value_bits = 0;
        check( address, mem::FaultKind::InvalidAccess );
    } );
}

SYMSALA_TEST( conditional_store_faults )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 8 );
        const auto retired = f.allocate( 4 );
        const auto empty = f.allocate( 0 );
        f.deallocate( retired );

        const auto readonly = f.allocate_with_permissions( 4, { .write = false } );
        auto spec = f.store_spec( 4 );
        spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );

        const auto check = [ & ]( const Expr &pointer, mem::FaultKind kind )
        {
            auto step = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 32 ), spec );

            SYMSALA_CHECK_EQUAL( {
                .actual = step.size(),
                .expected = 2u,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = step[ 0 ].guard,
                .expected = spec.enable,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = step[ 1 ].guard,
                .expected = !spec.enable,
            } );

            SYMSALA_CHECK( !step[ 0 ].is_success() );

            SYMSALA_CHECK_EQUAL( {
                .actual = step[ 0 ].fault().kind,
                .expected = kind,
            } );

            auto &disabled = MemoryFixture::success( step, 1 );

            const auto value = MemoryFixture::accept( disabled.state(),
                f.memory.load( std::move( disabled.state() ), address, f.load_spec( 8 ) ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = value.numeral_u64(),
                .expected = 0u,
            } );
        };

        check( f.pointer( 0 ), mem::FaultKind::InvalidAccess );
        check( empty, mem::FaultKind::InvalidAccess );
        check( f.offset( address, 7 ), mem::FaultKind::OutOfBounds );
        check( retired, mem::FaultKind::UseAfterLifetime );
        check( readonly, mem::FaultKind::PermissionDenied );

        spec.access.alignment = 8;
        check( address, mem::FaultKind::Misaligned );

        spec.access.alignment = 1;
        spec.access.byte_extent = 0;
        check( address, mem::FaultKind::InvalidAccess );

        spec.access.value_bits = 0;
        check( address, mem::FaultKind::InvalidAccess );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 8 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( conditional_unsupported_access )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto symbolic = f.symbolic_pointer( "pointer" );
        auto load_spec = f.load_spec( 4 );
        auto store_spec = f.store_spec( 4 );
        load_spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
        load_spec.fallback = f.ctx.bv_val( 42, 32 );
        store_spec.enable = load_spec.enable;

        const auto check = [ & ]( auto &step )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = step.size(),
                .expected = 2u,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = step[ 0 ].guard,
                .expected = load_spec.enable,
            } );
            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = step[ 1 ].guard,
                .expected = !load_spec.enable,
            } );

            SYMSALA_CHECK( !step[ 0 ].is_success() );

            SYMSALA_CHECK_EQUAL( {
                .actual = step[ 0 ].incomplete().kind,
                .expected = mem::IncompleteKind::Unsupported,
            } );

            auto &disabled = MemoryFixture::success( step, 1 );

            const auto value = MemoryFixture::accept( disabled.state(),
                f.memory.load( std::move( disabled.state() ), address, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( {
                .actual = value.numeral_u64(),
                .expected = 0u,
            } );
        };

        const std::array pointer_cases = { address, symbolic };

        for_subtests( combinations( pointer_cases ),
            [ & ]( const auto &pointer )
        {
            load_spec.access.byte_order = ByteOrder::Big;
            store_spec.access.byte_order = load_spec.access.byte_order;
            auto loaded = f.memory.load( f.memory.fork( f.state ), pointer, load_spec );
            auto stored = f.memory.store( f.memory.fork( f.state ), pointer,
                f.ctx.bv_val( 7, 32 ), store_spec );

            check( loaded );
            check( stored );

            SYMSALA_CHECK_EXPR( f.solvers, {
                .actual = MemoryFixture::success( loaded, 1 ).value(),
                .expected = *load_spec.fallback,
            } );
        } );
        auto wrong_value = f.memory.store( f.memory.fork( f.state ),
            address, f.ctx.bv_val( 7, 8 ), store_spec );

        check( wrong_value );
    } );
}

SYMSALA_TEST( enable_and_fallback_types )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        smt::Context other( smt::ProviderKind::Z3 );
        const auto address = f.allocate( 4 );
        auto load_spec = f.load_spec( 4 );
        auto store_spec = f.store_spec( 4 );
        const std::array enable_cases =
            {
                f.ctx.bool_val( false ),
                f.ctx.fresh( "enable", f.ctx.bool_sort() ),
            };

        for_subtests( combinations( enable_cases ),
            [ & ]( const auto &enable )
        {
            load_spec.enable = enable;
            load_spec.fallback.reset();
            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.memory.load( std::move( f.state ), address, load_spec ) );

            const std::array fallback_cases =
                {
                    Expr{},
                    f.ctx.bool_val( false ),
                    f.ctx.bv_val( 0, 8 ),
                };

            for_subtests( combinations( fallback_cases ),
                [ & ]( const auto &fallback )
            {
                load_spec.fallback = fallback;
                SYMSALA_CHECK_THROWS_AS( exc::Error,
                    f.memory.load( std::move( f.state ), address, load_spec ) );
            } );
        } );

        load_spec.fallback = other.terms().bv_val( 0, 32 );

        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.memory.load( std::move( f.state ), address, load_spec ) );

        load_spec.fallback = f.ctx.bv_val( 0, 32 );

        const std::array invalid_enable_cases =
            {
                Expr{},
                f.ctx.bv_val( 1, 1 ),
                other.terms().bool_val( false ),
            };

        for_subtests( combinations( invalid_enable_cases ),
            [ & ]( const auto &enable )
        {
            load_spec.enable = enable;
            store_spec.enable = enable;

            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.memory.load( std::move( f.state ), address, load_spec ) );
            SYMSALA_CHECK_THROWS_AS( exc::Error,
                f.memory.store( std::move( f.state ), address,
                    f.ctx.bv_val( 1, 32 ), store_spec ) );
        } );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( simplified_enable )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto address = f.allocate( 4 );
        const auto predicate = f.ctx.fresh( "predicate", f.ctx.bool_sort() );
        auto load_spec = f.load_spec( 4 );
        auto store_spec = f.store_spec( 4 );
        load_spec.enable = predicate == predicate;

        const auto value = MemoryFixture::accept( f.state,
            f.memory.load( std::move( f.state ), address, load_spec ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = value.numeral_u64(),
            .expected = 0u,
        } );

        store_spec.enable = !load_spec.enable;
        store_spec.access.byte_extent = 0;
        store_spec.access.alignment = 3;
        store_spec.access.byte_order = ByteOrder::Big;

        MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ),
            f.pointer( 0 ), f.ctx.bv_val( 7, 8 ), store_spec ) );
        load_spec.enable = store_spec.enable;
        load_spec.access = store_spec.access;
        load_spec.fallback = f.ctx.bv_val( 42, 32 );

        const auto fallback = MemoryFixture::accept( f.state,
            f.memory.load( std::move( f.state ), f.pointer( 0 ), load_spec ) );

        SYMSALA_CHECK_EQUAL( {
            .actual = fallback.numeral_u64(),
            .expected = 42u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( initial_contents )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto zero = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Zero );
        const auto symbolic = f.allocate( 4, mem::StorageDuration::Heap,
            mem::InitialContents::Symbolic );
        const auto first = f.load( symbolic, 4 );
        const auto second = f.load( symbolic, 4 );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( zero, 4 ).numeral_u64(),
            .expected = 0u,
        } );
        SYMSALA_CHECK( !first.is_numeral() );
        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = first,
            .expected = second,
        } );
    } );
}

SYMSALA_TEST( alignment_and_permissions )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        mem::AllocRequest request
        {
            .size = f.pointer( 4 ),
            .alignment = 16,
            .contents = mem::InitialContents::Zero,
            .permissions = { .write = false }
        };

        const auto address = MemoryFixture::accept( f.state,
            f.memory.allocate( std::move( f.state ), request ) ).base;

        SYMSALA_CHECK_EQUAL( {
            .actual = *address.numeral_u64() % 16,
            .expected = 0u,
        } );

        const auto permission_denied_step = f.memory.store( std::move( f.state ),
            address, f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) );

        f.check_fault( {
            .step = permission_denied_step,
            .expected = mem::FaultKind::PermissionDenied,
        } );

        const auto unsupported_step = f.memory.allocate( std::move( f.state ),
            mem::AllocRequest{ .size = f.pointer( 4 ), .alignment = 3 } );

        f.check_incomplete( {
            .step = unsupported_step,
            .expected = mem::IncompleteKind::Unsupported,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.load( address, 4 ).numeral_u64(),
            .expected = 0u,
        } );
    } );
}

SYMSALA_TEST( zero_size_access )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        const auto empty = f.allocate( 0 );

        const auto invalid_access_step = f.memory.load(
            std::move( f.state ), empty, f.load_spec( 1 ) );

        f.check_fault( {
            .step = invalid_access_step,
            .expected = mem::FaultKind::InvalidAccess,
        } );
    } );
}

SYMSALA_TEST( allocation_exhaustion )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        MemoryFixture f( bits );

        f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );

        const auto result = f.memory.allocate( std::move( f.state ),
            mem::AllocRequest{ .size = f.pointer( 1 ) } );

        SYMSALA_CHECK( !result.first.is_success() );

        SYMSALA_CHECK( result.first.guard.is_true() );
        SYMSALA_CHECK_EQUAL( {
            .actual = result.first.incomplete().kind,
            .expected = mem::IncompleteKind::ResourceLimit,
        } );
    } );
}

} // namespace sala::sym::test
