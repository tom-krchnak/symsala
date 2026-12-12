#include "framework.hpp"
#include "fixture/backend_faults.hpp"
#include "fixture/allocator.hpp"
#include "fixture/memory.hpp"

#include <array>

namespace sala::sym::test
{

SYMSALA_TEST( concrete_snapshots )
{
    for_pointer_widths( []( unsigned bits )
    {
        AllocatorFixture f( bits );
        std::vector< u64 > bases;
        for ( unsigned i = 0; i < 300; ++i )
        {
            const auto on_stack = mem::StorageDuration::Stack;
            bases.push_back( f.allocate( 2, on_stack, i % 3 ).base );
        }

        const auto heap = f.allocate( 4 ).base;
        auto child = f.ledger;
        auto assigned = f.ledger;
        assigned = child;
        child.retire_scope( 1 );

        SYMSALA_CHECK( !child.deallocate( heap ) );
        SYMSALA_CHECK( f.ledger.find( heap )->live );
        SYMSALA_CHECK( assigned.find( heap )->live );

        for ( unsigned i = 0; i < bases.size(); ++i )
        {
            SYMSALA_CHECK( child.find( bases[ i ] )->live == ( i % 3 != 1 ) );
            SYMSALA_CHECK( f.ledger.find( bases[ i ] )->live );
            SYMSALA_CHECK( assigned.find( bases[ i ] )->live );
            SYMSALA_CHECK( child.find( bases[ i ] + 1 )->base == bases[ i ] );
        }

        SYMSALA_CHECK( !child.find( 0 ) );
        SYMSALA_CHECK( !child.find( heap + 4 ) );

        auto request = mem::AllocRequest{};
        const auto a = child.allocate( f.layout, request, 3 );
        const auto b = f.ledger.allocate( f.layout, request, 5 );

        SYMSALA_CHECK( a && b );
        SYMSALA_CHECK( a.value().base == b.value().base );
        SYMSALA_CHECK( child.find( a.value().base )->size == 3 );
        SYMSALA_CHECK( f.ledger.find( b.value().base )->size == 5 );
    } );
}

SYMSALA_TEST( symbolic_null_free_preserves_shared_chunks )
{
    for_pointer_widths( [ ]( unsigned bits )
    {
        BackendFaultFixture f;
        AllocatorFixture concrete( bits );
        for ( u32 i = 0; i < 257; ++i )
        {
            concrete.allocate( 2 );
        }

        auto parent = concrete.ledger;
        parent.promote( f.ctx, concrete.layout );
        auto child = parent;
        const auto address = f.ctx.fresh( "address", f.ctx.bv_sort( bits ) );
        const std::array nulls = { f.ctx.bv_zero( bits ), address - address };
        const std::array indices = { 0u, 128u, 256u };

        for ( const auto &pointer : nulls )
        {
            const auto before = f.faults.simplifications;
            SYMSALA_CHECK( child.symbolic().deallocate( pointer ).is_true() );
            SYMSALA_CHECK( f.faults.simplifications - before <= 1u );

            for ( const auto index : indices )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = &child.symbolic().allocations()[ index ],
                    .expected = &parent.symbolic().allocations()[ index ],
                } );
                SYMSALA_CHECK( child.symbolic().allocations()[ index ].alive.is_true() );
            }
        }
    } );
}

SYMSALA_TEST( symbolic_free_detaches_only_changed_chunks )
{
    for_pointer_widths( [ ]( unsigned bits )
    {
        BackendFaultFixture f;
        AllocatorFixture concrete( bits );
        for ( u32 i = 0; i < 257; ++i )
        {
            concrete.allocate( 2 );
        }

        auto parent = concrete.ledger;
        parent.promote( f.ctx, concrete.layout );
        auto child = parent;
        const auto target = parent.symbolic().allocations()[ 129 ].base;
        const std::array indices = { 0u, 128u, 256u };

        SYMSALA_CHECK( child.symbolic().deallocate( target ).is_true() );
        SYMSALA_CHECK( child.symbolic().allocations()[ 129 ].alive.is_false() );
        SYMSALA_CHECK( parent.symbolic().allocations()[ 129 ].alive.is_true() );
        SYMSALA_CHECK( concrete.ledger.find( *target.numeral_u64() )->live );

        for ( const auto index : indices )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = &child.symbolic().allocations()[ index ]
                    == &parent.symbolic().allocations()[ index ],
                .expected = index != 128,
            } );
        }

        const auto retired = child;
        const std::array invalid = { target, f.ctx.bv_val( 2, bits ), f.ctx.bv_ones( bits ) };
        for ( const auto &pointer : invalid )
        {
            SYMSALA_CHECK( child.symbolic().deallocate( pointer ).is_false() );

            for ( const auto index : indices )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = &child.symbolic().allocations()[ index ],
                    .expected = &retired.symbolic().allocations()[ index ],
                } );
            }
        }
    } );
}

SYMSALA_TEST( promoted_snapshots )
{
    for_pointer_widths( []( unsigned bits )
    {
        MemoryFixture f( bits );
        AllocatorFixture concrete( bits );
        for ( unsigned i = 0; i < 260; ++i )
            concrete.allocate( 1, mem::StorageDuration::Stack, i % 2 );

        const auto heap = concrete.allocate( 1 ).base;
        auto parent = concrete.ledger;
        parent.promote( f.ctx, concrete.layout );
        auto child = parent;
        child.retire_scope( 1 );

        const auto valid = child.symbolic().deallocate( f.ctx.bv_val( heap, bits ) );
        SYMSALA_CHECK( valid.simplify().is_true() );

        const auto &records = child.symbolic().allocations();
        const auto &original = parent.symbolic().allocations();
        SYMSALA_CHECK( records.size() == 261 );

        for ( unsigned i = 0; i < 260; ++i )
        {
            SYMSALA_CHECK( original[ i ].alive.is_true() );
            SYMSALA_CHECK( records[ i ].alive.simplify().is_true() == ( i % 2 == 0 ) );
            SYMSALA_CHECK( records[ i ].base.identical( original[ i ].base ) );
        }

        SYMSALA_CHECK( records.back().alive.simplify().is_false() );
        SYMSALA_CHECK( original.back().alive.is_true() );
        SYMSALA_CHECK( concrete.ledger.find( heap )->live );
    } );
}

} // namespace sala::sym::test
