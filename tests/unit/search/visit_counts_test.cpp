#include "fixture/combinations.hpp"
#include "search/fixture/visit_counts.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <random>
#include <type_traits>


namespace sala::sym::test
{

SYMSALA_TEST( visit_counts_preserve_ranks_at_chunk_and_instruction_boundaries )
{
    const std::array limits = { u64( 0 ), u64( 1 ), u64( 15 ), u64( 16 ),
        u64( 17 ), u64( 127 ), u64( 128 ), u64( 129 ), u64( 255 ), u64( 256 ),
        u64( 257 ), u64( 4097 ), std::numeric_limits< u64 >::max() };

    for_subtests( combinations( limits ), [ & ]( const u64 limit )
    {
        VisitCountsOracle f( limit );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.counts.size(),
            .expected = 0u
        } );
        SYMSALA_CHECK_THROWS_AS( exc::Error, f.counts.get( limit ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error, f.counts.observe( limit ) );
        if ( limit == 0 )
            return;

        const std::array ids = { u64( 0 ), limit - 1, limit / 2,
            std::min( limit - 1, u64( 15 ) ), std::min( limit - 1, u64( 16 ) ),
            std::min( limit - 1, u64( 127 ) ), std::min( limit - 1, u64( 128 ) ),
            std::min( limit - 1, u64( 256 ) ) };

        for ( const auto id : ids )
        {
            f.check( id );
            f.observe( id );
            f.check( id );
            f.check( 0 );
            f.check( limit - 1 );
        }
    } );
}

SYMSALA_TEST( visit_counts_retained_prefixes_remain_independent )
{
    search::VisitCounts counts( 4097 );
    std::vector< search::VisitCounts > prefixes;
    prefixes.reserve( 1024 );
    for ( u64 id = 0; id < 1024; ++id )
    {
        prefixes.push_back( counts );
        counts.observe( id );
    }

    for ( u64 id = 0; id < prefixes.size(); ++id )
    {
        auto &prefix = prefixes[ id ];
        SYMSALA_CHECK_EQUAL( {
            .actual = prefix.size(),
            .expected = id
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = prefix.get( id ).first_rank,
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = prefix.get( id ).count,
            .expected = 0u
        } );

        prefix.observe( 4096 );
        SYMSALA_CHECK_EQUAL( {
            .actual = prefix.get( 4096 ).first_rank,
            .expected = id + 1
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = counts.get( 4096 ).count,
            .expected = 0u
        } );
    }
    SYMSALA_CHECK_EQUAL( {
        .actual = counts.size(),
        .expected = 1024u
    } );
}

SYMSALA_TEST( visit_counts_match_an_oracle_across_forks )
{
    const std::array limits = { u64( 1 ), u64( 129 ), u64( 4097 ) };
    const std::array seeds = { u64( 1 ), u64( 0xc3005 ) };

    for_subtests( combinations( limits, seeds ),
        [ & ]( const u64 limit, const u64 seed )
    {
        std::mt19937_64 random( seed );
        std::array branches = { VisitCountsOracle( limit ),
            VisitCountsOracle( limit ), VisitCountsOracle( limit ) };

        for ( u32 step = 0; step < 512; ++step )
        {
            const auto selected = random() % branches.size();
            auto &branch = branches[ selected ];
            const auto id = random() % limit;
            if ( random() % 3 == 0 )
                branches[ ( selected + 1 ) % branches.size() ] = branch;
            else
                branch.observe( id );

            for ( const auto &snapshot : branches )
                snapshot.check( id );
        }
    } );
}

SYMSALA_TEST( visit_counts_value_copies_and_moves )
{
    using Counts = search::VisitCounts;
    static_assert( std::is_nothrow_copy_constructible_v< Counts > );
    static_assert( std::is_nothrow_copy_assignable_v< Counts > );
    static_assert( std::is_nothrow_move_constructible_v< Counts > );
    static_assert( std::is_nothrow_move_assignable_v< Counts > );

    Counts original( 129 );
    original.observe( 128 );
    original.observe( 0 );
    auto moved = std::move( original );
    SYMSALA_CHECK_EQUAL( {
        .actual = original.size(),
        .expected = 0u
    } );

    original.observe( 64 );
    SYMSALA_CHECK_EQUAL( {
        .actual = original.get( 64 ).first_rank,
        .expected = 1u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = moved.get( 0 ).first_rank,
        .expected = 2u
    } );

    moved = std::move( original );
    SYMSALA_CHECK_EQUAL( {
        .actual = original.size(),
        .expected = 0u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = moved.get( 128 ).count,
        .expected = 0u
    } );

    auto copy = moved;
    copy.observe( 64 );
    SYMSALA_CHECK_EQUAL( {
        .actual = moved.get( 64 ).count,
        .expected = 1u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = copy.get( 64 ).count,
        .expected = 2u
    } );
}

} // namespace sala::sym::test
