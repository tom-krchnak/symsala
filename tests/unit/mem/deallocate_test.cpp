#include "framework.hpp"
#include "fixture/memory.hpp"
#include "eval/fixture/evaluator.hpp"

#include <array>
#include <initializer_list>
#include <utility>


namespace sala::sym::test
{

SYMSALA_TEST( deallocate )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';

        subtest( prefix + "null_pointer_constructors_use_the_target_layout", [ = ]
        {
            MemoryFixture f( bits );
            const auto &memory = f.memory;
            const auto null = memory.null_ptr();

            SYMSALA_CHECK( null.is_bv() );
            SYMSALA_CHECK_EQUAL( null.width(), bits );
            SYMSALA_CHECK_EQUAL( null.numeral_u64(), 0u );
            SYMSALA_CHECK( &null.ctx() == &f.ctx );

            f.fault( f.memory.load( f.memory.fork( f.state ), null, f.load_spec( 1 ) ),
                mem::FaultKind::InvalidAccess );

            EvaluatorFixture evaluator( {}, {}, bits );
            const auto &access = *evaluator.memory;
            const auto exec_null = access.null_ptr();

            SYMSALA_CHECK_EQUAL( exec_null.width(), bits );
            SYMSALA_CHECK_EQUAL( exec_null.numeral_u64(), 0u );
            SYMSALA_CHECK( &exec_null.ctx() == &evaluator.ctx );
        } );

        subtest( prefix + "free_null_is_a_noop", [ = ]
        {
            MemoryFixture f( bits );
            f.deallocate( f.memory.null_ptr() );
            const auto address = f.allocate( 4 );
            f.store( address, f.ctx.bv_val( 42, 32 ) );

            f.deallocate( f.pointer( 0 ) );
            f.deallocate( address - address );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 42u );
        } );

        subtest( prefix + "free_retires_all_aliases", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 8 );
            f.store( address, f.ctx.bv_val( 0x12345678, 32 ) );
            const auto alias = f.offset( address, 0 );
            const auto interior = f.offset( address, 3 );

            f.deallocate( alias );

            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.load( std::move( f.state ), interior, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.store( std::move( f.state ), address, f.ctx.bv_val( 1, 32 ), f.store_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.deallocate( std::move( f.state ), address ), mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "invalid_free_does_not_change_live_allocations", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            f.store( address, f.ctx.bv_val( 99, 32 ) );

            for ( const auto offset : { 1u, 3u, 4u } )
            {
                f.fault( f.memory.deallocate( std::move( f.state ), f.offset( address, offset ) ),
                    mem::FaultKind::InvalidFree );
                SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 99u );
            }
            f.fault( f.memory.deallocate( std::move( f.state ), f.pointer( f.memory.layout().max() ) ),
                mem::FaultKind::InvalidFree );

            f.deallocate( address );
        } );

        subtest( prefix + "non_heap_allocations_cannot_be_freed", [ = ]
        {
            MemoryFixture f( bits );
            for ( const auto duration : { mem::StorageDuration::Global, mem::StorageDuration::Stack } )
            {
                const auto address = f.allocate( 4, duration );
                f.store( address, f.ctx.bv_val( 17, 32 ) );

                f.fault( f.memory.deallocate( std::move( f.state ), address ), mem::FaultKind::InvalidFree );
                SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 17u );
            }
        } );

        subtest( prefix + "zero_size_heap_can_be_freed_once", [ = ]
        {
            MemoryFixture f( bits );
            const auto empty = f.allocate( 0 );
            const auto next = f.allocate( 1 );

            f.deallocate( empty );

            f.fault( f.memory.deallocate( std::move( f.state ), empty ), mem::FaultKind::InvalidFree );
            SYMSALA_CHECK_EQUAL( f.load( next, 1 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "symbolic_and_malformed_free_addresses", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto symbolic = f.ctx.fresh( "free_address", f.ctx.bv_sort( bits ) );

            auto freed = f.memory.deallocate( f.memory.fork( f.state ), symbolic );
            SYMSALA_CHECK_EQUAL( freed.size(), 2u );
            SYMSALA_CHECK( freed[ 0 ].is_success() );

            const auto valid = ( symbolic == f.memory.null_ptr() ) || ( symbolic == address );
            SYMSALA_CHECK_EXPR( f.solvers, freed[ 0 ].guard, valid );
            SYMSALA_CHECK_EQUAL( freed[ 1 ].fault().kind, mem::FaultKind::InvalidFree );
            SYMSALA_CHECK_EXPR( f.solvers, freed[ 1 ].guard, !valid );

            f.incomplete( f.memory.deallocate( std::move( f.state ), f.ctx.bool_val( false ) ) );
            f.incomplete( f.memory.deallocate( std::move( f.state ), f.ctx.bv_val( 0, bits == 32 ? 64 : 32 ) ) );

            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );

            f.deallocate( address );
        } );

        subtest( prefix + "invalid_or_foreign_expressions_are_rejected", [ = ]
        {
            MemoryFixture f( bits );
            smt::Context other( smt::ProviderKind::Z3 );
            const auto foreign = other.terms().bv_val( 0, bits );

            SYMSALA_CHECK_THROWS_AS( f.memory.deallocate( std::move( f.state ), Expr{} ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.memory.deallocate( std::move( f.state ), foreign ), exc::Error );

            f.deallocate( f.pointer( 0 ) );
        } );

        subtest( prefix + "free_does_not_follow_pointer_contents", [ = ]
        {
            MemoryFixture f( bits );
            const auto holder = f.allocate( bits / 8 );
            const auto target = f.allocate( 4 );
            f.store( holder, target );
            f.store( target, f.ctx.bv_val( 123, 32 ) );

            f.deallocate( holder );

            SYMSALA_CHECK_EQUAL( f.load( target, 4 ).numeral_u64(), 123u );
            f.fault( f.memory.load( std::move( f.state ), holder, f.load_spec( bits / 8 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "free_does_not_reuse_or_resurrect_addresses", [ = ]
        {
            MemoryFixture f( bits );
            const auto old = f.allocate( 4 );
            f.deallocate( old );
            const auto fresh = f.allocate( 4 );

            SYMSALA_CHECK( *fresh.numeral_u64() > *old.numeral_u64() );
            SYMSALA_CHECK_EQUAL( f.load( fresh, 4 ).numeral_u64(), 0u );
            f.fault( f.memory.load( std::move( f.state ), old, f.load_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "freed_uninitialized_memory_reports_lifetime_fault", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4, mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            f.deallocate( address );

            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "free_requires_no_read_or_write_permission", [ = ]
        {
            MemoryFixture f( bits );
            mem::AllocRequest request{ .size = f.pointer( 4 ),
                .permissions = { .read = false, .write = false } };
            const auto address = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;

            f.deallocate( address );

            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "free_maximum_extent_does_not_walk_the_byte_range", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( f.memory.layout().max(),
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto last = f.pointer( f.memory.layout().max() );
            f.store( last, f.ctx.bv_val( 0xab, 8 ) );

            f.deallocate( address );

            f.fault( f.memory.load( std::move( f.state ), last, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.deallocate( std::move( f.state ), address ), mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "free_is_path_local", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            f.store( address, f.ctx.bv_val( 42, 32 ) );
            auto child = f.memory.fork( f.state );

            MemoryFixture::accept( child, f.memory.deallocate( std::move( child ), address ) );

            f.fault( f.memory.load( std::move( child ), address, f.load_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 42u );
            auto live_copy = f.memory.fork( f.state );
            f.deallocate( address );
            const auto value = MemoryFixture::accept( live_copy,
                f.memory.load( std::move( live_copy ), address, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EQUAL( value.numeral_u64(), 42u );
        } );

        subtest( prefix + "one_past_pointer_can_be_the_next_allocation_base", [ = ]
        {
            MemoryFixture f( bits );
            const auto first = f.allocate( 4 );
            const auto second = f.allocate( 4 );
            f.store( first, f.ctx.bv_val( 11, 32 ) );
            const auto boundary = f.offset( first, 4 );

            SYMSALA_CHECK_EXPR( f.solvers, boundary, second );
            f.deallocate( boundary );

            SYMSALA_CHECK_EQUAL( f.load( first, 4 ).numeral_u64(), 11u );
            f.fault( f.memory.load( std::move( f.state ), second, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.deallocate( first );
        } );

        subtest( prefix + "alignment_padding_is_not_an_allocation", [ = ]
        {
            MemoryFixture f( bits );
            const auto first = f.allocate( 1 );
            mem::AllocRequest request{ .size = f.pointer( 4 ), .alignment = 16,
                .contents = mem::InitialContents::Zero };
            const auto aligned = MemoryFixture::accept( f.state,
                f.memory.allocate( std::move( f.state ), request ) ).base;

            SYMSALA_CHECK_EQUAL( aligned.numeral_u64(), 16u );
            for ( const auto address : { 2u, 8u, 15u, 20u } )
                f.fault( f.memory.deallocate( std::move( f.state ), f.pointer( address ) ),
                    mem::FaultKind::InvalidFree );

            SYMSALA_CHECK_EQUAL( f.load( first, 1 ).numeral_u64(), 0u );
            SYMSALA_CHECK_EQUAL( f.load( aligned, 4 ).numeral_u64(), 0u );
            f.deallocate( aligned );
            f.deallocate( first );
        } );

        subtest( prefix + "zero_size_free_at_last_address_does_not_reset_the_cursor", [ = ]
        {
            MemoryFixture f( bits );
            const auto large = f.allocate( f.memory.layout().max() - 1,
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            f.store( large, f.ctx.bv_val( 0x5a, 8 ) );
            const auto empty = f.allocate( 0 );

            SYMSALA_CHECK_EQUAL( empty.numeral_u64(), f.memory.layout().max() );
            f.deallocate( empty );
            f.fault( f.memory.deallocate( std::move( f.state ), empty ), mem::FaultKind::InvalidFree );
            SYMSALA_CHECK_EQUAL( f.load( large, 1 ).numeral_u64(), 0x5au );

            f.deallocate( large );
            const auto allocated = f.memory.allocate( std::move( f.state ),
                mem::AllocRequest{ .size = f.pointer( 1 ) } );

            SYMSALA_CHECK( !allocated.first.is_success() );
            SYMSALA_CHECK( allocated.first.guard.is_true() );
            SYMSALA_CHECK_EQUAL( allocated.first.incomplete().kind,
                mem::IncompleteKind::ResourceLimit );
        } );

        subtest( prefix + "maximum_pointer_is_still_an_interior_pointer", [ = ]
        {
            MemoryFixture f( bits );
            const auto base = f.allocate( f.memory.layout().max(),
                mem::StorageDuration::Heap, mem::InitialContents::Uninitialized );
            const auto last = f.pointer( f.memory.layout().max() );
            f.store( last, f.ctx.bv_val( 0x7b, 8 ) );

            f.fault( f.memory.deallocate( std::move( f.state ), last ), mem::FaultKind::InvalidFree );
            SYMSALA_CHECK_EQUAL( f.load( last, 1 ).numeral_u64(), 0x7bu );
            f.deallocate( base );
        } );

        subtest( prefix + "free_uses_pointer_width_arithmetic", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto max = f.pointer( f.memory.layout().max() );
            const auto wrapped_null = max + f.pointer( 1 );
            const auto wrapped_base = max + f.pointer( 2 );

            SYMSALA_CHECK_EQUAL( address.numeral_u64(), 1u );
            f.deallocate( wrapped_null );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
            f.deallocate( wrapped_base );

            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "conditional_free_preserves_both_lifetime_possibilities", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto condition = f.ctx.fresh( "choose_free", f.ctx.bool_sort() );
            const auto ambiguous = ite( condition, address, f.memory.null_ptr() );
            const auto same_base = ite( condition, address, address );

            auto freed = f.memory.deallocate( f.memory.fork( f.state ), ambiguous );
            SYMSALA_CHECK( freed[ 0 ].is_success() );
            SYMSALA_CHECK_EXPR( f.solvers, freed[ 0 ].guard, f.ctx.bool_val( true ) );

            auto loaded = f.memory.load( f.memory.fork(
                freed[ 0 ].state() ), address, f.load_spec( 4 ) );

            SYMSALA_CHECK_EQUAL( loaded.size(), 2u );
            SYMSALA_CHECK( loaded[ 0 ].is_success() );
            SYMSALA_CHECK_EXPR( f.solvers, loaded[ 0 ].guard, !condition );
            SYMSALA_CHECK_EQUAL( loaded[ 1 ].fault().kind,
                mem::FaultKind::UseAfterLifetime );
            SYMSALA_CHECK_EXPR( f.solvers, loaded[ 1 ].guard, condition );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );

            f.deallocate( same_base );
            f.fault( f.memory.deallocate( std::move( f.state ),
                address ), mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "free_does_not_truncate_wrong_width_addresses", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            const auto wide_alias = f.ctx.bv_val( *address.numeral_u64(), bits + 8 );
            const auto narrow_alias = f.ctx.bv_val( *address.numeral_u64(), bits - 8 );

            f.incomplete( f.memory.deallocate( std::move( f.state ), wide_alias ) );
            f.incomplete( f.memory.deallocate( std::move( f.state ), narrow_alias ) );
            SYMSALA_CHECK_EQUAL( f.load( address, 4 ).numeral_u64(), 0u );
            f.deallocate( address );
        } );

        subtest( prefix + "disabled_access_does_not_resurrect_freed_memory", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            f.deallocate( address );
            auto store_spec = f.store_spec( 4 );
            store_spec.enable = f.ctx.bool_val( false );
            MemoryFixture::accept( f.state, f.memory.store( std::move( f.state ), address,
                f.ctx.bv_val( 91, 32 ), store_spec ) );

            auto load_spec = f.load_spec( 4 );
            load_spec.enable = f.ctx.bool_val( false );
            load_spec.fallback = f.ctx.bv_val( 17, 32 );
            const auto fallback = MemoryFixture::accept( f.state,
                f.memory.load( std::move( f.state ), address, load_spec ) );

            SYMSALA_CHECK_EQUAL( fallback.numeral_u64(), 17u );
            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 4 ) ),
                mem::FaultKind::UseAfterLifetime );
            f.fault( f.memory.deallocate( std::move( f.state ), address ), mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "forking_after_free_preserves_retirement", [ = ]
        {
            MemoryFixture f( bits );
            const auto address = f.allocate( 4 );
            f.deallocate( address );
            auto child = f.memory.fork( f.state );

            f.fault( f.memory.deallocate( std::move( child ), address ), mem::FaultKind::InvalidFree );
            f.fault( f.memory.load( std::move( child ), address, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );

            const auto fresh = MemoryFixture::accept( child, f.memory.allocate( std::move( child ),
                mem::AllocRequest{ .size = f.pointer( 4 ) } ) ).base;

            SYMSALA_CHECK( *fresh.numeral_u64() > *address.numeral_u64() );
            f.fault( f.memory.deallocate( std::move( f.state ), fresh ), mem::FaultKind::InvalidFree );
            f.fault( f.memory.load( std::move( f.state ), address, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "child_only_allocations_cannot_be_freed_in_parent", [ = ]
        {
            MemoryFixture f( bits );
            const auto common = f.allocate( 4 );
            auto child = f.memory.fork( f.state );
            const auto child_only = MemoryFixture::accept( child, f.memory.allocate( std::move( child ),
                mem::AllocRequest{ .size = f.pointer( 4 ) } ) ).base;

            f.fault( f.memory.deallocate( std::move( f.state ), child_only ), mem::FaultKind::InvalidFree );
            SYMSALA_CHECK_EQUAL( f.load( common, 4 ).numeral_u64(), 0u );
            MemoryFixture::accept( child, f.memory.deallocate( std::move( child ), child_only ) );
            f.fault( f.memory.load( std::move( child ), child_only, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "free_does_not_clear_a_shared_page", [ = ]
        {
            MemoryFixture f( bits );
            const auto first = f.allocate( 4 );
            const auto second = f.allocate( 4 );
            const auto symbolic = f.ctx.fresh( "neighbor", f.ctx.bv_sort( 32 ) );
            f.store( first, f.ctx.bv_val( 42, 32 ) );
            f.store( second, symbolic );
            auto child = f.memory.fork( f.state );

            MemoryFixture::accept( child, f.memory.deallocate( std::move( child ), first ) );
            const auto child_neighbor = MemoryFixture::accept( child,
                f.memory.load( std::move( child ), second, f.load_spec( 4 ) ) );

            SYMSALA_CHECK_EXPR( f.solvers, child_neighbor, symbolic );
            SYMSALA_CHECK_EXPR( f.solvers, f.load( second, 4 ), symbolic );
            SYMSALA_CHECK_EQUAL( f.load( first, 4 ).numeral_u64(), 42u );
        } );

        subtest( prefix + "heap_base_need_not_have_pointer_alignment", [ = ]
        {
            MemoryFixture f( bits );
            f.allocate( 1 );
            const auto address = f.allocate( 4 );

            SYMSALA_CHECK_EQUAL( address.numeral_u64(), 2u );
            f.deallocate( address );
            f.fault( f.memory.deallocate( std::move( f.state ), address ), mem::FaultKind::InvalidFree );
        } );

        subtest( prefix + "saved_pointer_value_outlives_its_storage", [ = ]
        {
            MemoryFixture f( bits );
            const auto holder = f.allocate( bits / 8 );
            const auto target = f.allocate( 4 );
            f.store( holder, target );
            const auto saved = f.load( holder, bits / 8 );
            f.deallocate( holder );

            f.deallocate( saved );

            f.fault( f.memory.load( std::move( f.state ), target, f.load_spec( 1 ) ),
                mem::FaultKind::UseAfterLifetime );
        } );

        subtest( prefix + "FREE_instruction_applies_immediately", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            const auto address = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.memory->store( *f.state, address, 4, f.value( 42, 32 ) );
            f.set_local( 0, address );
            f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
            SYMSALA_CHECK_EXPR( f.solvers,
                f.memory->load( *f.state, f.local( 0 ), bits / 8 ), address );
            SYMSALA_CHECK_THROWS_AS( f.memory->load( *f.state, address, 4 ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.memory->store( *f.state, address, 4, f.value( 1, 32 ) ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.evaluator->step( *f.state ), exc::Error );
        } );

        subtest( prefix + "FREE_null_instruction_is_a_noop", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            f.set_local( 0, 0 );
            f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

            for ( unsigned i = 0; i < 2; ++i )
            {
                const auto result = f.evaluator->step( *f.state );
                SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
                SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
            }
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, f.local( 0 ), bits / 8 ).numeral_u64(), 0u );
        } );

        constexpr std::array descriptors =
        {
            std::pair{ "local", Descriptor::LOCAL },
            std::pair{ "parameter", Descriptor::PARAMETER },
            std::pair{ "static", Descriptor::STATIC },
        };
        for ( const auto &[ name, descriptor ] : descriptors )
        {
            subtest( prefix + "FREE_operand_" + name, [ = ]
            {
                EvaluatorFixture f( { bits / 8 }, {}, bits );
                f.add_storage( descriptor, { bits / 8 } );
                const auto target = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.value( 4, bits ) } );
                f.set_storage( descriptor, 0, *target.numeral_u64() );
                f.add( Opcode::FREE, { { 0, descriptor } } );

                const auto result = f.evaluator->step( *f.state );
                const auto source = descriptor == Descriptor::LOCAL ? f.local( 0 )
                    : descriptor == Descriptor::PARAMETER ? f.parameter( 0 ) : f.state->statics.at( 0 );

                SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
                SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( *f.state, source, bits / 8 ), target );
                SYMSALA_CHECK_THROWS_AS( f.memory->deallocate( *f.state, target ), exc::Error );
                SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
            } );
        }

        subtest( prefix + "FREE_null_constant_does_not_free_constant_storage", [ = ]
        {
            const auto zeros = bits == 32 ? std::initializer_list< u8 >{ 0, 0, 0, 0 }
                : std::initializer_list< u8 >{ 0, 0, 0, 0, 0, 0, 0, 0 };
            EvaluatorFixture f( {}, { zeros }, bits );
            f.add( Opcode::FREE, { { 0, Descriptor::CONSTANT } } );

            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, f.state->constants.at( 0 ), bits / 8 ).numeral_u64(), 0u );
        } );

        subtest( prefix + "FREE_non_heap_target_preserves_its_contents", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

            for ( const auto duration : { mem::StorageDuration::Global, mem::StorageDuration::Stack } )
            {
                const auto target = f.memory->allocate( *f.state,
                    mem::AllocRequest{ .size = f.value( 4, bits ), .duration = duration, .scope = 1 } );
                f.memory->store( *f.state, target, 4, f.value( 67, 32 ) );
                f.set_local( 0, target );

                SYMSALA_CHECK_THROWS_AS( f.evaluator->step( *f.state ), exc::Error );
                SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, target, 4 ).numeral_u64(), 67u );
                SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
            }
        } );

        subtest( prefix + "FREE_uninitialized_operand_can_be_retried", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            const auto target = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.memory->store( *f.state, target, 4, f.value( 38, 32 ) );
            f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

            SYMSALA_CHECK_THROWS_AS( f.evaluator->step( *f.state ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, target, 4 ).numeral_u64(), 38u );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );

            f.set_local( 0, target );
            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
            SYMSALA_CHECK_THROWS_AS( f.memory->load( *f.state, target, 4 ), exc::Error );
        } );

        subtest( prefix + "FREE_symbolic_operand_does_not_choose_a_branch", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            const auto target = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.memory->store( *f.state, target, 4, f.value( 73, 32 ) );
            const auto condition = f.ctx.fresh( "free_or_null", f.ctx.bool_sort() );
            const auto pointer = ite( condition, target, f.memory->null_ptr() );
            f.set_local( 0, pointer );
            f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

            const auto result = f.evaluator->step( *f.state );
            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );

            const auto access = mem::memory_data( f.state->mem ).allocator
                .symbolic().check_access( target, 4, mem::AccessKind::Read );

            SYMSALA_CHECK_EXPR( f.solvers, access.valid, !condition );
            SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( *f.state, f.local( 0 ), bits / 8 ), pointer );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );

        subtest( prefix + "MemoryAccess_failure_preserves_the_execution_state", [ = ]
        {
            EvaluatorFixture f( { bits / 8 }, {}, bits );
            const auto address = f.memory->allocate( *f.state,
                mem::AllocRequest{ .size = f.value( 4, bits ) } );
            f.memory->store( *f.state, address, 4, f.value( 91, 32 ) );
            const auto interior = address + f.value( 1, bits );

            f.set_local( 0, interior );
            f.add( Opcode::FREE, { { 0, Descriptor::LOCAL } } );

            SYMSALA_CHECK_THROWS_AS( f.evaluator->step( *f.state ), exc::Error );
            SYMSALA_CHECK_EQUAL( f.memory->load( *f.state, address, 4 ).numeral_u64(), 91u );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );

            f.set_local( 0, address );
            const auto result = f.evaluator->step( *f.state );
            SYMSALA_CHECK( result_is< exec::eval::Advance >( result ) );
        } );
    }
}

} // namespace sala::sym::test
