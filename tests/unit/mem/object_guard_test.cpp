#include "fixture/object_storage.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( proved_containment_only_discharges_the_current_allocation_guard )
{
    for_pointer_widths( []( u32 bits )
    {
        ObjectStorageFixture f( bits );
        const auto base = f.allocate( 160, mem::StorageDuration::Heap,
            mem::InitialContents::Uninitialized );
        const auto i = f.address();
        const auto ptr = base + i * f.pointer( 8 );

        f.path = { sge( i, f.pointer( 0 ) ), slt( i, f.pointer( 10 ) ) };
        auto flat = f.flat_copy( f.state );
        auto spec = f.store_spec( 4 );
        spec.enable = f.ctx.fresh( "enabled", f.ctx.bool_sort() );

        const auto value = f.ctx.bv_val( 1234, 32 );
        auto a = f.memory.store( f.memory.fork( f.state ), ptr, value, spec, f.path );
        auto b = f.memory.store( f.memory.fork( flat ), ptr, value, spec, f.path );
        f.same_guards( a, b );

        for ( u64 k = 0; k < 2; ++k )
        {
            f.same_bytes( f.granted( a, k ).state(), f.granted( b, k ).state() );
            f.check_equivalent( {
                .actual = f.granted( a, k ).guard,
                .expected = k ? !spec.enable : spec.enable,
            } );
        }

        f.compare_load( f.state, flat, ptr, f.load_spec( 4 ) );

        auto aligned = f.load_spec( 4 );
        aligned.access.alignment = 4;
        f.compare_load( f.state, flat, ptr, aligned );
        f.deallocate( base );
        f.compare_load( f.state, f.flat_copy( f.state ), ptr, f.load_spec( 4 ) );
    } );
}

} // namespace sala::sym::test
