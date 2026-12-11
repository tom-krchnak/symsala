#include "exec/fixture/path_sharing.hpp"
#include "exec/fixture/path_memory.hpp"
#include "fixture/combinations.hpp"

#include <algorithm>
#include <array>
#include <new>
#include <unordered_map>


namespace sala::sym::test
{

SYMSALA_TEST( path_copies_share_constraint_storage_and_membership_index )
{
    const std::array lengths = { 0u, 16u, 256u, 4096u };
    const std::array cache_modes = { false, true };

    for_subtests( combinations( lengths, cache_modes ),
        [ & ]( u32 length, bool materialized )
    {
        PathSharingFixture f( length );
        if ( materialized )
            (void) f.path.constraints();

        exec::PathCond child;
        const auto before = f.faults.retains;
        PathAllocationProbe probe;
        child = f.path;
        const auto allocations = probe.finish();
        const auto retains = f.faults.retains - before;

        SYMSALA_CHECK( allocations.calls <= 1 );
        SYMSALA_CHECK( allocations.bytes <= 1024 );
        SYMSALA_CHECK( retains <= 16 );
        f.check_prefix( child );
        f.check_prefix( f.path );
    } );
}

SYMSALA_TEST( path_fork_and_append_do_not_copy_the_constraint_prefix )
{
    const std::array lengths = { 0u, 16u, 256u, 4096u };
    const std::array cache_modes = { false, true };

    for_subtests( combinations( lengths, cache_modes ),
        [ & ]( u32 length, bool materialized )
    {
        PathSharingFixture f( length );
        if ( materialized )
            (void) f.path.constraints();

        exec::PathCond child;
        const auto before = f.faults.retains;
        PathAllocationProbe probe;
        child = f.path;
        child.add( f.guard );
        const auto allocations = probe.finish();
        const auto retains = f.faults.retains - before;

        SYMSALA_CHECK( allocations.calls <= 80 );
        SYMSALA_CHECK( allocations.bytes <= 16 * 1024 );
        SYMSALA_CHECK( retains <= 32 );
        f.check_prefix( child, true );
        f.check_prefix( f.path );
        SYMSALA_CHECK( !child.known_feasible() );
    } );
}

SYMSALA_TEST( state_forks_share_long_path_storage )
{
    const std::array lengths = { 0u, 16u, 256u, 4096u };

    for_subtests( combinations( lengths ),
        [ & ]( u32 length )
    {
        PathSharingFixture f( length );
        exec::StateManager states( f._stats.exec );
        auto &parent = states.create( mem::State{} );
        parent.path_cond = f.path;
        (void) parent.path_cond.constraints();

        const auto before = f.faults.retains;
        PathAllocationProbe probe;
        auto &child = states.fork( parent );
        const auto allocations = probe.finish();
        const auto retains = f.faults.retains - before;

        SYMSALA_CHECK( allocations.calls <= 5 );
        SYMSALA_CHECK( allocations.bytes <= 4096 );
        SYMSALA_CHECK( retains <= 16 );

        child.path_cond.add( f.guard );
        f.check_prefix( child.path_cond, true );
        f.check_prefix( parent.path_cond );
    } );
}

SYMSALA_TEST( path_caches_and_collision_buckets_preserve_order_and_sibling_isolation )
{
    const std::array lengths = { 1u, 32u, 512u };
    const std::array hash_modes = { PathHash::Native, PathHash::Zero,
        PathHash::Maximum, PathHash::SingleBit };

    for_subtests( combinations( lengths, hash_modes ),
        [ & ]( u32 length, PathHash mode )
    {
        PathSharingFixture f( length, path_hash_mapping( mode ) );
        const auto original = f.path.constraints();
        auto child = f.path;
        auto assigned = child;
        SYMSALA_CHECK_EQUAL( {
            .actual = child.constraints().data(),
            .expected = original.data(),
        } );

        PathAllocationProbe probe;
        for ( const auto &symbol : f.symbols )
            assigned.add( symbol );

        assigned.add( f.ctx.TRUE );
        const auto duplicate_allocations = probe.finish();
        SYMSALA_CHECK_EQUAL( {
            .actual = duplicate_allocations.calls,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = assigned.constraints().data(),
            .expected = original.data(),
        } );

        child.add( f.guard );
        f.check_prefix( child, true );
        f.check_prefix( f.path );
        const auto other = f.ctx.fresh( "sibling", f.ctx.bool_sort() );
        f.path.add( other );
        SYMSALA_CHECK( f.path.constraints().back().identical( other ) );

        f.check_prefix( assigned );
        f.check_prefix( child, true );
        for ( u64 i = 0; i < original.size(); ++i )
            SYMSALA_CHECK( original[ i ].identical( f.symbols[ i ] ) );

        const auto recent = child.recent_constraints();
        SYMSALA_CHECK( recent.back().identical( f.guard ) );

        const auto expected_size = std::min< u64 >( length + 1, 8 );
        SYMSALA_CHECK_EQUAL( {
            .actual = recent.size(),
            .expected = expected_size,
        } );
        const auto all = child.constraints();
        for ( u64 i = 0; i < recent.size(); ++i )
            SYMSALA_CHECK( recent[ i ].identical( all[ all.size() - recent.size() + i ] ) );

        auto moved = std::move( child );
        SYMSALA_CHECK( child.empty() );

        f.check_prefix( moved, true );
        assigned = std::move( moved );
        SYMSALA_CHECK( moved.empty() );
        f.check_prefix( assigned, true );
    } );
}

SYMSALA_TEST( path_insertion_allocation_failures_preserve_order_index_and_cache )
{
    const std::array lengths = { 0u, 64u };
    const std::array cache_modes = { false, true };
    const std::array sharing_modes = { false, true };
    const std::array hash_modes = { PathHash::Native, PathHash::Zero };

    for_subtests( combinations( lengths, cache_modes, sharing_modes, hash_modes ),
        [ & ]( u32 length, bool materialized, bool shared, PathHash mode )
    {
        bool reached_success = false;
        for ( u32 allowance = 0; allowance < 80; ++allowance )
        {
            PathSharingFixture f( length, path_hash_mapping( mode ) );
            if ( materialized )
                (void) f.path.constraints();

            auto child = shared ? f.path : std::move( f.path );
            const auto *cached = materialized ? child.constraints().data() : nullptr;
            const auto feasible = child.known_feasible();
            bool failed = false;

            try
            {
                PathAllocationProbe probe( allowance );
                child.add( f.guard );
            }
            catch ( const std::bad_alloc & )
            {
                failed = true;
            }

            if ( failed )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = child.known_feasible(),
                    .expected = feasible,
                } );
                SYMSALA_CHECK( !child.known_truth( f.guard ) );

                if ( materialized )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = child.constraints().data(),
                        .expected = cached,
                    } );
                }

                f.check_prefix( child );
                child.add( f.guard );
            }

            f.check_prefix( child, true );
            child.add( f.guard );
            f.check_prefix( child, true );
            if ( shared )
                f.check_prefix( f.path );
            else
                SYMSALA_CHECK( f.path.empty() );

            if ( !failed )
            {
                reached_success = true;
                break;
            }
        }

        SYMSALA_CHECK( reached_success );
    } );
}

SYMSALA_TEST( path_materialization_allocation_failures_do_not_publish_partial_views )
{
    const std::array hash_modes = { PathHash::Native,
        PathHash::Zero, PathHash::SingleBit };

    for_subtests( combinations( hash_modes ),
        [ & ]( PathHash mode )
    {
        PathSharingFixture f( 64, path_hash_mapping( mode ) );
        const auto parent = f.path.constraints();
        bool reached_success = false;

        for ( u32 allowance = 0; allowance < 8; ++allowance )
        {
            auto child = f.path;
            child.add( f.guard );
            bool failed = false;
            try
            {
                PathAllocationProbe probe( allowance );
                (void) child.constraints();
            }
            catch ( const std::bad_alloc & )
            {
                failed = true;
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = f.path.constraints().data(),
                .expected = parent.data(),
            } );
            f.check_prefix( f.path );
            f.check_prefix( child, true );

            const auto known = child.known_truth( f.guard );
            SYMSALA_CHECK( known.has_value() );
            SYMSALA_CHECK( known.value() );

            if ( !failed )
            {
                reached_success = true;
                break;
            }
        }

        SYMSALA_CHECK( reached_success );
    } );
}

SYMSALA_TEST( recent_path_queries_do_not_materialize_long_constraint_prefixes )
{
    const std::array lengths = { 16u, 256u, 4096u };

    for_subtests( combinations( lengths ),
        [ & ]( u32 length )
    {
        PathSharingFixture f( length );
        PathAllocationProbe probe;
        const auto recent = f.path.recent_constraints();
        const auto known = f.path.known_truth( f.symbols.back() );
        const auto allocations = probe.finish();

        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.path.size(),
            .expected = length,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = recent.size(),
            .expected = 8u,
        } );
        SYMSALA_CHECK( known.has_value() );
        SYMSALA_CHECK( known.value() );
    } );
}

SYMSALA_TEST( concrete_memory_accesses_do_not_materialize_certified_path_prefixes )
{
    enum class Access { Load, Store, ProbeLoad, ProbeStore };
    const std::array accesses = { Access::Load, Access::Store,
        Access::ProbeLoad, Access::ProbeStore };

    for_subtests( combinations( pointer_widths, accesses ),
        [ & ]( u32 bits, Access access )
    {
        PathMemoryFixture f( bits );
        const auto value = f.ctx.bv_val( 73, 128 );
        const auto queries = f._stats.solver.queries;
        const auto before = f.faults.retains;


        bool succeeded = false;
        PathAllocationProbe probe;
        if ( access == Access::Load )
        {
            const auto loaded = f.memory.load( *f.state, f.address, 16 );
            succeeded = loaded.size() == 1 && loaded.front().result.has_value();
        }
        else if ( access == Access::Store )
        {
            const auto stored = f.memory.store( *f.state, f.address, 16, value );
            succeeded = stored.size() == 1 && stored.front().result.has_value();
        }
        else if ( access == Access::ProbeLoad )
            succeeded = f.memory.probe_load( *f.state, f.address, 16 ).has_value();
        else
            succeeded = f.memory.probe_store( *f.state, f.address, 16, value ).has_value();

        const auto allocations = probe.finish();
        const auto retains = f.faults.retains - before;

        SYMSALA_CHECK( succeeded );
        SYMSALA_CHECK( allocations.bytes <= 32 * 1024 );
        SYMSALA_CHECK( retains <= 1024 );
        SYMSALA_CHECK_EQUAL( {
            .actual = f._stats.solver.queries,
            .expected = queries,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state->path_cond.size(),
            .expected = 4097u,
        } );
    } );
}

SYMSALA_TEST( path_radix_history_handles_every_hash_bit_without_linear_depth )
{
    std::unordered_map< u64, u64 > hashes;

    PathSharingFixture f( 0, [ & ]( u64 hash )
    {
        const auto [entry, inserted] = hashes.try_emplace( hash, 0 );
        if ( inserted )
            entry->second = hashes.size() <= 64
                ? u64( 1 ) << ( hashes.size() - 1 ) : 0;
        return entry->second;
    } );

    for ( u32 attempt = 0; hashes.size() < 64 && attempt < 256; ++attempt )
    {
        f.symbols.push_back( f.ctx.fresh( "bit", f.ctx.bool_sort() ) );
        f.path.add( f.symbols.back() );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = hashes.size(),
        .expected = 64u,
    } );

    for ( u32 attempt = 0; hashes.size() == 64 && attempt < 256; ++attempt )
    {
        f.guard = f.ctx.fresh( "zero_hash", f.ctx.bool_sort() );
        (void) f.guard.identity_hash();
    }
    SYMSALA_CHECK_EQUAL( {
        .actual = hashes.size(),
        .expected = 65u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.guard.identity_hash(),
        .expected = 0u,
    } );

    auto child = f.path;
    PathAllocationProbe probe;
    child.add( f.guard );
    const auto allocations = probe.finish();

    SYMSALA_CHECK( allocations.calls <= 80 );
    f.check_prefix( f.path );
    f.check_prefix( child, true );

    child.add( f.symbols.front() );
    f.check_prefix( child, true );
}

} // namespace sala::sym::test
