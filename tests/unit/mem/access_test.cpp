#include "framework.hpp"
#include "fixture/memory.hpp"

#include <memory>
#include <type_traits>


namespace sala::sym::test
{

SYMSALA_TEST( memory_access )
{
    subtest( "outcome_accessors_hide_success_and_error_storage", []
    {
        MemoryFixture f( 64 );
        using Outcome = mem::Outcome< u64, Expr >;

        Outcome success{ f.ctx.bool_val( true ),
            mem::Success< u64, Expr >{ 7, f.ctx.bv_val( 42, 32 ) } };
        SYMSALA_CHECK( success.is_success() );
        SYMSALA_CHECK( !success.is_error() );
        SYMSALA_CHECK( !success.is_fault() );
        SYMSALA_CHECK( !success.is_incomplete() );
        success.state() = 8;
        success.value() = f.ctx.bv_val( 43, 32 );
        const auto &read_success = success;
        SYMSALA_CHECK_EQUAL( read_success.state(), 8u );
        SYMSALA_CHECK_EQUAL( read_success.value().numeral_u64(), 43u );
        static_assert( std::is_same_v< decltype( read_success.value() ), const Expr & > );
        static_assert( std::is_same_v< decltype( read_success.state() ), const u64 & > );

        Outcome fault{ f.ctx.bool_val( true ), mem::OutOfBounds( "invalid range" ) };
        SYMSALA_CHECK( !fault.is_success() );
        SYMSALA_CHECK( fault.is_error() );
        SYMSALA_CHECK( fault.is_fault() );
        SYMSALA_CHECK( !fault.is_incomplete() );
        static_assert( std::is_same_v< decltype( fault.fault() ), const mem::Fault & > );
        static_assert( std::is_same_v< decltype( fault.error() ), const mem::Error & > );
        static_assert( std::is_same_v< decltype( fault.error().fault() ), const mem::Fault & > );
        const auto &read_fault = fault;
        SYMSALA_CHECK_EQUAL( read_fault.fault().kind, mem::FaultKind::OutOfBounds );
        SYMSALA_CHECK_EQUAL( read_fault.error().reason(), "invalid range" );
        static_assert( std::is_same_v< decltype( read_fault.fault() ), const mem::Fault & > );
        SYMSALA_CHECK_THROWS_AS( read_fault.incomplete(), exc::Error );

        Outcome incomplete{ f.ctx.bool_val( false ), mem::ResourceLimit( "budget" ) };
        SYMSALA_CHECK( !incomplete.is_success() );
        SYMSALA_CHECK( incomplete.is_error() );
        SYMSALA_CHECK( !incomplete.is_fault() );
        SYMSALA_CHECK( incomplete.is_incomplete() );
        static_assert( std::is_same_v< decltype( incomplete.incomplete() ),
            const mem::Incomplete & > );
        static_assert( std::is_same_v< decltype( incomplete.error().incomplete() ),
            const mem::Incomplete & > );
        const auto &read_incomplete = incomplete;
        SYMSALA_CHECK_EQUAL( read_incomplete.incomplete().kind,
            mem::IncompleteKind::ResourceLimit );
        SYMSALA_CHECK_EQUAL( read_incomplete.error().reason(), "budget" );
        SYMSALA_CHECK( read_incomplete.guard.is_false() );
        static_assert( std::is_same_v< decltype( read_incomplete.incomplete() ),
            const mem::Incomplete & > );
        SYMSALA_CHECK_THROWS_AS( read_incomplete.fault(), exc::Error );
    } );

    subtest( "outcome_accessors_support_move_only_state_and_values", []
    {
        MemoryFixture f( 64 );
        using Pointer = std::unique_ptr< u64 >;
        using Outcome = mem::Outcome< Pointer, Pointer >;
        Outcome outcome{ f.ctx.bool_val( true ), mem::Success< Pointer, Pointer >{
            std::make_unique< u64 >( 7 ), std::make_unique< u64 >( 42 ) } };

        auto moved = std::move( outcome );
        auto state = std::move( moved.state() );
        auto value = std::move( moved.value() );
        SYMSALA_CHECK_EQUAL( *state, 7u );
        SYMSALA_CHECK_EQUAL( *value, 42u );
    } );

    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "error_results_preserve_the_guard", [ = ]
        {
            MemoryFixture f( bits );
            using Step = mem::Memory::Step< Unit >;

            const auto incomplete = Step::incomplete( f.ctx.bool_val( true ), "not implemented" );
            const auto fault = Step::invalid_access( f.ctx.bool_val( true ), "invalid address" );
            const auto disabled = Step::incomplete( f.ctx.bool_val( false ), "disabled outcome" );

            f.incomplete( incomplete );
            f.fault( fault, mem::FaultKind::InvalidAccess );
            SYMSALA_CHECK( disabled.first.guard.is_false() );
            SYMSALA_CHECK_EQUAL(
                disabled.first.incomplete().reason,
                "disabled outcome" );
        } );

        subtest( prefix + "step_error_factories_preserve_category_and_reason", [ = ]
        {
            MemoryFixture f( bits );
            using Step = mem::Memory::Step< Unit >;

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
                f.fault( step, kind );
                SYMSALA_CHECK_EQUAL( step.first.fault().reason, "fault reason" );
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
                f.incomplete( step, kind );
                SYMSALA_CHECK_EQUAL( step.first.incomplete().reason, "incomplete reason" );
            }
        } );

        subtest( prefix + "little_endian_scalar_access_crosses_a_page", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 300, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );

            SYMSALA_CHECK_EQUAL( address.numeral_u64(), 1u );
            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );

            f.store( f.offset( address, 254 ), f.ctx.bv_val( 0x12345678, 32 ) );

            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 254 ), 4 ).numeral_u64(), 0x12345678u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 254 ), 1 ).numeral_u64(), 0x78u );
            SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 257 ), 1 ).numeral_u64(), 0x12u );
        } );

        subtest( prefix + "forked_scalar_writes_preserve_parent_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 300, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto target = f.offset( address, 254 );
            f.store( target, f.ctx.bv_val( 0x12345678, 32 ) );
            auto child = f.memory.fork( f.state );

            MemoryFixture::accept( child, f.memory.store( std::move( child ), target,
                f.ctx.bv_val( 7, 32 ), f.store_spec( 4 ) ) );
            const auto value = MemoryFixture::accept( child,
                f.memory.load( std::move( child ), target, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 7u );
            SYMSALA_CHECK_EQUAL( f.load( target, 4 ).numeral_u64(), 0x12345678u );

            const auto symbolic = f.ctx.fresh( "parent_value", f.ctx.bv_sort( 32 ) );
            f.store( address, symbolic );

            SYMSALA_CHECK_EXPR( f.solvers, f.load( address, 4 ), symbolic );
            f.fault( f.memory.load( std::move( child ), address, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );
        } );

        subtest( prefix + "null_and_out_of_bounds_scalar_access", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 300 );

            f.fault( f.memory.load( std::move( f.state ), f.pointer( 0 ), f.load_spec( 4 ) ),
                mem::FaultKind::InvalidAccess );
            f.fault( f.memory.load( std::move( f.state ),
                f.offset( address, 299 ), f.load_spec( 4 ) ),
                mem::FaultKind::OutOfBounds );
        } );

        subtest( prefix + "symbolic_scalar_address_and_allocation_extent", [ = ]
        {
            MemoryFixture f( bits );
            const auto symbolic = f.ctx.fresh( "address", f.ctx.bv_sort( bits ) );

            f.incomplete( f.memory.load( std::move( f.state ), symbolic, f.load_spec( 4 ) ) );
            f.incomplete( f.memory.store( std::move( f.state ), symbolic,
                f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) ) );
            f.incomplete( f.memory.allocate( std::move( f.state ),
                mem::AllocRequest{ .size = symbolic } ) );
        } );

        subtest( prefix + "misaligned_scalar_access", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.access.alignment = 4;
            store_spec.access.alignment = 4;

            f.fault( f.memory.load( std::move( f.state ), address, load_spec ),
                mem::FaultKind::Misaligned );
            f.fault( f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 1, 32 ), store_spec ), mem::FaultKind::Misaligned );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "big_endian_scalar_access_is_unsupported", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.access.byte_order = ByteOrder::Big;
            store_spec.access.byte_order = ByteOrder::Big;

            f.incomplete( f.memory.load( std::move( f.state ), address, load_spec ) );
            f.incomplete( f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 1, 32 ), store_spec ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_scalar_enable_selects_load_or_fallback", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.load_spec( 4 );
            spec.enable = enable;
            spec.fallback = f.ctx.bv_val( 42, 32 );
            const auto value = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), address, spec ) );

            SYMSALA_CHECK_EXPR( f.solvers, value,
                f.ctx.make( Expr::Op::Ite, enable, f.ctx.bv_val( 0, 32 ), *spec.fallback ) );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_scalar_store_splits_enabled_and_disabled_states", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            auto spec = f.store_spec( 4 );
            spec.enable = enable;
            auto step = f.memory.store( f.memory.fork( f.state ), address,
                f.ctx.bv_val( 7, 32 ), spec );

            SYMSALA_CHECK_EQUAL( step.size(), 2u );
            SYMSALA_CHECK_EXPR( f.solvers, step[ 0 ].guard, enable );
            SYMSALA_CHECK_EXPR( f.solvers, step[ 1 ].guard,
                f.ctx.make( Expr::Op::Not, enable ) );

            auto &enabled = MemoryFixture::success( step, 0 );
            auto &disabled = MemoryFixture::success( step, 1 );
            const auto written = MemoryFixture::accept( enabled.state(),
                f.memory.load( std::move( enabled.state() ), address, f.load_spec( 4 ) ) );
            const auto unchanged = MemoryFixture::accept( disabled.state(),
                f.memory.load( std::move( disabled.state() ), address, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( written.numeral_u64(), 7u );
            SYMSALA_CHECK_EQUAL( unchanged.numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "disabled_scalar_access_does_not_touch_null", [ = ]
        {
            MemoryFixture f( bits );
            auto store_spec = f.store_spec( 4 );
            store_spec.enable = f.ctx.bool_val( false );
            MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ), f.pointer( 0 ),
                f.ctx.bv_val( 7, 32 ), store_spec ) );

            auto load_spec = f.load_spec( 4 );
            load_spec.enable = f.ctx.bool_val( false );
            load_spec.fallback = f.ctx.bv_val( 42, 32 );
            const auto value = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), f.pointer( 0 ), load_spec ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 42u );
        } );

        subtest( prefix + "low_bit_loads_and_stores_use_one_complete_byte", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 2 );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );
            load_spec.access.value_bits = 1;
            load_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
            store_spec.access.value_bits = 1;
            store_spec.access.sub_byte = mem::SubBytePolicy::LowBit;

            for ( const auto byte : { 0xfeu, 0xffu } )
            {
                f.store( address, f.ctx.bv_val( byte, 8 ) );
                const auto value = MemoryFixture::accept( f.state,
                    f.memory.load( std::move( f.state ), address, load_spec ) );

                SYMSALA_CHECK_EQUAL( value.width(), 1u );
                SYMSALA_CHECK_EQUAL( value.numeral_u64(), byte & 1 );
            }

            f.store( f.offset( address, 1 ), f.ctx.bv_val( 0xab, 8 ) );

            for ( const auto bit : { 0u, 1u } )
            {
                MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ),
                    address, f.ctx.bv_val( bit, 1 ), store_spec ) );

                SYMSALA_CHECK_EQUAL( f.load( address, 1 ).numeral_u64(), bit );
                SYMSALA_CHECK_EQUAL( f.load( f.offset( address, 1 ), 1 ).numeral_u64(), 0xabu );
            }
        } );

        subtest( prefix + "symbolic_low_bit_roundtrip_and_conditional_fallback", [ = ]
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

            SYMSALA_CHECK_EXPR( f.solvers, byte, f.ctx.make( Expr::Op::ZExt, bit, 7 ) );
            f.fault( f.memory.load( std::move( disabled.state() ), address, f.load_spec( 1 ) ),
                mem::FaultKind::Uninitialized );
            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 1 ) ),
                mem::FaultKind::Uninitialized );

            auto load_spec = f.load_spec( 1 );
            load_spec.access.value_bits = 1;
            load_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
            load_spec.enable = enable;
            load_spec.fallback = f.ctx.bv_val( 0, 1 );
            const auto value = MemoryFixture::accept( enabled.state(),
                f.memory.load( std::move( enabled.state() ), address, load_spec ) );

            SYMSALA_CHECK_EXPR( f.solvers, value,
                f.ctx.make( Expr::Op::Ite, enable, bit, *load_spec.fallback ) );
        } );

        subtest( prefix + "unsupported_sub_byte_layouts_do_not_mutate_memory", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 2 );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );

            for ( const auto width : { 1u, 2u, 7u, 8u, 9u } )
            {
                for ( const auto policy : { mem::SubBytePolicy::ByteMultiple, mem::SubBytePolicy::LowBit } )
                {
                    if ( ( width == 8 && policy == mem::SubBytePolicy::ByteMultiple )
                            || ( width == 1 && policy == mem::SubBytePolicy::LowBit ) )
                        continue;

                    load_spec.access.value_bits = width;
                    load_spec.access.sub_byte = policy;
                    store_spec.access.value_bits = width;
                    store_spec.access.sub_byte = policy;

                    f.incomplete( f.memory.load( std::move( f.state ), address, load_spec ) );
                    f.incomplete( f.memory.store( std::move( f.state ), address,
                        f.ctx.bv_val( 1, width ), store_spec ) );
                }
            }
            load_spec.access.value_bits = 1;
            load_spec.access.byte_extent = 2;
            load_spec.access.sub_byte = mem::SubBytePolicy::LowBit;
            f.incomplete( f.memory.load( std::move( f.state ), address, load_spec ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 2 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "empty_scalar_accesses_are_faults", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 1 );
            auto load_spec = f.load_spec( 1 );
            auto store_spec = f.store_spec( 1 );

            for ( const auto empty_width : { false, true } )
            {
                load_spec.access.value_bits = empty_width ? 0 : 8;
                load_spec.access.byte_extent = empty_width ? 1 : 0;
                store_spec.access = load_spec.access;
                store_spec.access.kind = mem::AccessKind::Write;

                f.fault( f.memory.load( std::move( f.state ), address, load_spec ),
                    mem::FaultKind::InvalidAccess );
                f.fault( f.memory.store( std::move( f.state ), address,
                    f.ctx.bv_val( 1, 8 ), store_spec ), mem::FaultKind::InvalidAccess );
            }

            SYMSALA_CHECK_EQUAL( f.load( address, 1 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "conditional_store_preserves_disabled_initialization_and_forks", [ = ]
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

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 0x12345678u );

            f.fault( f.memory.load( std::move( disabled.state() ), target, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );
            MemoryFixture::accept( enabled.state(), f.memory.store( std::move( enabled.state() ),
                marker, f.ctx.bv_val( 0xcc, 8 ), f.store_spec( 1 ) ) );
            const auto unchanged = MemoryFixture::accept( disabled.state(),
                f.memory.load( std::move( disabled.state() ), marker, f.load_spec( 1 ) ) );

            SYMSALA_CHECK_EQUAL( unchanged.numeral_u64(), 0x5au );
            SYMSALA_CHECK_EQUAL( f.load( marker, 1 ).numeral_u64(), 0x5au );

            f.fault( f.memory.load( std::move( f.state ), target, f.load_spec( 4 ) ),
                mem::FaultKind::Uninitialized );
        } );

        subtest( prefix + "conditional_load_faults_only_when_enabled", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            const auto uninitialized = f.allocate( 4, mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto retired = f.allocate( 4 );
            const auto empty = f.allocate( 0 );
            f.deallocate( retired );

            mem::AllocRequest request{ .size = f.pointer( 4 ), .contents = mem::InitialContents::Zero,
                .permissions = { .read = false } };
            const auto unreadable = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            auto spec = f.load_spec( 4 );
            spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            spec.fallback = f.ctx.bv_val( 42, 32 );

            const auto check = [ & ]( const Expr &pointer, mem::FaultKind kind )
            {
                auto step = f.memory.load( f.memory.fork( f.state ), pointer, spec );

                SYMSALA_CHECK_EQUAL( step.size(), 2u );
                SYMSALA_CHECK_EXPR( f.solvers, step[ 0 ].guard, spec.enable );
                SYMSALA_CHECK_EXPR( f.solvers, step[ 1 ].guard,
                    f.ctx.make( Expr::Op::Not, spec.enable ) );

                SYMSALA_CHECK( !step[ 0 ].is_success() );

                SYMSALA_CHECK_EQUAL( step[ 0 ].fault().kind, kind );

                auto &disabled = MemoryFixture::success( step, 1 );

                SYMSALA_CHECK_EXPR( f.solvers, disabled.value(), *spec.fallback );

                const auto value = MemoryFixture::accept( disabled.state(),
                    f.memory.load( std::move( disabled.state() ), address, f.load_spec( 4 ) ) );

                SYMSALA_CHECK_EQUAL( value.numeral_u64(), 0u );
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

        subtest( prefix + "conditional_store_faults_leave_disabled_storage_unchanged", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            const auto retired = f.allocate( 4 );
            const auto empty = f.allocate( 0 );
            f.deallocate( retired );

            mem::AllocRequest request{ .size = f.pointer( 4 ), .contents = mem::InitialContents::Zero,
                .permissions = { .write = false } };
            const auto readonly = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;
            auto spec = f.store_spec( 4 );
            spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );

            const auto check = [ & ]( const Expr &pointer, mem::FaultKind kind )
            {
                auto step = f.memory.store( f.memory.fork( f.state ), pointer,
                    f.ctx.bv_val( 7, 32 ), spec );

                SYMSALA_CHECK_EQUAL( step.size(), 2u );
                SYMSALA_CHECK_EXPR( f.solvers, step[ 0 ].guard, spec.enable );
                SYMSALA_CHECK_EXPR( f.solvers, step[ 1 ].guard,
                    f.ctx.make( Expr::Op::Not, spec.enable ) );

                SYMSALA_CHECK( !step[ 0 ].is_success() );

                SYMSALA_CHECK_EQUAL( step[ 0 ].fault().kind, kind );

                auto &disabled = MemoryFixture::success( step, 1 );
                const auto value = MemoryFixture::accept( disabled.state(),
                    f.memory.load( std::move( disabled.state() ), address, f.load_spec( 8 ) ) );

                SYMSALA_CHECK_EQUAL( value.numeral_u64(), 0u );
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
            SYMSALA_CHECK_EQUAL( f.load( address, 8 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "conditional_unsupported_access_keeps_a_disabled_success", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto symbolic = f.ctx.fresh( "pointer", f.ctx.bv_sort( bits ) );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.enable = f.ctx.fresh( "enable", f.ctx.bool_sort() );
            load_spec.fallback = f.ctx.bv_val( 42, 32 );
            store_spec.enable = load_spec.enable;

            const auto check = [ & ]( auto &step )
            {
                SYMSALA_CHECK_EQUAL( step.size(), 2u );
                SYMSALA_CHECK_EXPR( f.solvers, step[ 0 ].guard, load_spec.enable );
                SYMSALA_CHECK_EXPR( f.solvers, step[ 1 ].guard,
                    f.ctx.make( Expr::Op::Not, load_spec.enable ) );

                SYMSALA_CHECK( !step[ 0 ].is_success() );

                SYMSALA_CHECK_EQUAL( step[ 0 ].incomplete().kind,
                    mem::IncompleteKind::Unsupported );

                auto &disabled = MemoryFixture::success( step, 1 );
                const auto value = MemoryFixture::accept( disabled.state(),
                    f.memory.load( std::move( disabled.state() ), address, f.load_spec( 4 ) ) );

                SYMSALA_CHECK_EQUAL( value.numeral_u64(), 0u );
            };

            for ( const auto &pointer : { address, symbolic } )
            {
                load_spec.access.byte_order = pointer.is_numeral()
                    ? ByteOrder::Big : ByteOrder::Little;
                store_spec.access.byte_order = load_spec.access.byte_order;
                auto loaded = f.memory.load( f.memory.fork( f.state ), pointer, load_spec );
                auto stored = f.memory.store( f.memory.fork( f.state ), pointer,
                    f.ctx.bv_val( 7, 32 ), store_spec );

                check( loaded );
                check( stored );

                SYMSALA_CHECK_EXPR( f.solvers,
                    MemoryFixture::success( loaded, 1 ).value(), *load_spec.fallback );
            }
            auto wrong_value = f.memory.store( f.memory.fork( f.state ), address,
                f.ctx.bv_val( 7, 8 ), store_spec );

            check( wrong_value );
        } );

        subtest( prefix + "enable_and_fallback_require_valid_typed_local_expressions", [ = ]
        {
            MemoryFixture f( bits );
            smt::Context other( smt::ProviderKind::Z3 );
            const auto address = f.allocate( 4 );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            for ( const auto &enable : { f.ctx.bool_val( false ),
                f.ctx.fresh( "enable", f.ctx.bool_sort() ) } )
            {
                load_spec.enable = enable;
                load_spec.fallback.reset();
                SYMSALA_CHECK_THROWS_AS( f.memory.load( std::move( f.state ),
                    address, load_spec ), exc::Error );

                for ( const auto &fallback : { Expr{}, f.ctx.bool_val( false ),
                    f.ctx.bv_val( 0, 8 ) } )
                {
                    load_spec.fallback = fallback;
                    SYMSALA_CHECK_THROWS_AS( f.memory.load( std::move( f.state ),
                        address, load_spec ), exc::Error );
                }
            }

            load_spec.fallback = other.terms().bv_val( 0, 32 );

            SYMSALA_CHECK_THROWS_AS( f.memory.load( std::move( f.state ),
                address, load_spec ), exc::Error );

            load_spec.fallback = f.ctx.bv_val( 0, 32 );

            for ( const auto &enable : { Expr{}, f.ctx.bv_val( 1, 1 ),
                other.terms().bool_val( false ) } )
            {
                load_spec.enable = enable;
                store_spec.enable = enable;

                SYMSALA_CHECK_THROWS_AS( f.memory.load( std::move( f.state ),
                    address, load_spec ), exc::Error );
                SYMSALA_CHECK_THROWS_AS( f.memory.store( std::move( f.state ),
                    address, f.ctx.bv_val( 1, 32 ), store_spec ), exc::Error );
            }

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "enable_simplifies_before_access_validation", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto predicate = f.ctx.fresh( "predicate", f.ctx.bool_sort() );
            auto load_spec = f.load_spec( 4 );
            auto store_spec = f.store_spec( 4 );
            load_spec.enable = f.ctx.make( Expr::Op::Eq, predicate, predicate );
            const auto value = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), address, load_spec ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 0u );

            store_spec.enable = f.ctx.make( Expr::Op::Not, load_spec.enable );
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

            SYMSALA_CHECK_EQUAL( fallback.numeral_u64(), 42u );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "initial_contents_are_zero_or_stable_symbolic_bytes", [ = ]
        {
            MemoryFixture f( bits );
            const auto zero = f.allocate( 4, mem::StorageDuration::Heap, mem::InitialContents::Zero );
            const auto symbolic = f.allocate( 4, mem::StorageDuration::Heap, mem::InitialContents::Symbolic );
            const auto first = f.load( symbolic, 4 );
            const auto second = f.load( symbolic, 4 );

            SYMSALA_CHECK_EQUAL( f.load( zero, 4 ).numeral_u64(), 0u );
            SYMSALA_CHECK( !first.is_numeral() );
            SYMSALA_CHECK_EXPR( f.solvers, first, second );
        } );

        subtest( prefix + "allocation_alignment_and_read_only_storage", [ = ]
        {
            MemoryFixture f( bits );
            mem::AllocRequest request{ .size = f.pointer( 4 ), .alignment = 16,
                .contents = mem::InitialContents::Zero, .permissions = { .write = false } };
            const auto address = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;

            SYMSALA_CHECK_EQUAL( *address.numeral_u64() % 16, 0u );
            f.fault( f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) ),
                mem::FaultKind::PermissionDenied );
            f.incomplete( f.memory.allocate( std::move( f.state ),
                mem::AllocRequest{ .size = f.pointer( 4 ), .alignment = 3 } ) );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "zero_size_storage_is_inaccessible", [ = ]
        {
            MemoryFixture f( bits );
            const auto empty = f.allocate( 0 );

            f.fault( f.memory.load( std::move( f.state ), empty, f.load_spec( 1 ) ),
                mem::FaultKind::InvalidAccess );
        } );

        subtest( prefix + "allocation_exhaustion_reports_a_resource_limit", [ = ]
        {
            MemoryFixture f( bits );
            f.allocate( f.memory.layout().max(), mem::StorageDuration::Heap,
                mem::InitialContents::Uninitialized );
            const auto result = f.memory.allocate( std::move( f.state ),
                mem::AllocRequest{ .size = f.pointer( 1 ) } );
            SYMSALA_CHECK( !result.first.is_success() );

            SYMSALA_CHECK( result.first.guard.is_true() );
            SYMSALA_CHECK_EQUAL( result.first.incomplete().kind,
                mem::IncompleteKind::ResourceLimit );
        } );
    }
}

} // namespace sala::sym::test
