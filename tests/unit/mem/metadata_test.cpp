#include "framework.hpp"
#include "fixture/allocator.hpp"
#include "fixture/memory.hpp"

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

        SYMSALA_CHECK( child.find( 0 ) == nullptr );
        SYMSALA_CHECK( child.find( heap + 4 ) == nullptr );

        auto request = mem::AllocRequest{};
        const auto a = child.allocate( f.layout, request, 3 );
        const auto b = f.ledger.allocate( f.layout, request, 5 );

        SYMSALA_CHECK( a && b );
        SYMSALA_CHECK( a.value().base == b.value().base );
        SYMSALA_CHECK( child.find( a.value().base )->size == 3 );
        SYMSALA_CHECK( f.ledger.find( b.value().base )->size == 5 );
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
