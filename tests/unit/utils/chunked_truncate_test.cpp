#include "framework.hpp"
#include "fixture/chunked.hpp"
#include "fixture/combinations.hpp"
#include "exec/fixture/path_allocations.hpp"
#include "utils/chunked.hpp"

#include <array>
#include <vector>


namespace sala::sym::test
{

SYMSALA_TEST( chunked_truncation_preserves_siblings_and_independent_suffixes )
{
    const std::array retained = { 0u, 1u, 3u, 4u, 5u, 7u, 8u, 9u, 12u, 13u };
    const std::array sharing = { false, true };

    for_subtests( combinations( retained, sharing ),
        [ & ]( u32 keep, bool shared )
    {
        util::Chunked< CopyRecord, 4 > records;
        for ( u32 i = 0; i < 13; ++i )
            records.push_back( CopyRecord( i ) );

        auto child = shared ? records : std::move( records );
        CopyRecord::copies = 0;
        child.truncate( keep );

        SYMSALA_CHECK_EQUAL( {
            .actual = child.size(),
            .expected = keep
        } );
        SYMSALA_CHECK( CopyRecord::copies <= 3 );

        for ( u32 i = 0; i < keep; ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = child[ i ].value,
                .expected = i
            } );
        }

        child.push_back( CopyRecord( 99 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = child.back().value,
            .expected = 99u
        } );

        if ( shared )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = records.size(),
                .expected = 13u
            } );

            for ( u32 i = 0; i < 13; ++i )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = records[ i ].value,
                    .expected = i
                } );
            }
        }
        else
            SYMSALA_CHECK( records.empty() );
    } );
}

SYMSALA_TEST( chunked_truncation_allocation_failures_preserve_complete_values )
{
    const std::array retained = { 0u, 1u, 4u, 5u, 8u, 9u, 13u };

    for_subtests( combinations( retained ),
        [ & ]( u32 keep )
    {
        bool succeeded = false;
        for ( u32 allowance = 0; allowance < 8; ++allowance )
        {
            util::Chunked< u32, 4 > records;
            for ( u32 i = 0; i < 13; ++i )
                records.push_back( i );

            auto child = records;
            bool failed = false;
            try
            {
                PathAllocationProbe probe( allowance );
                child.truncate( keep );
            }
            catch ( const std::bad_alloc & )
            {
                failed = true;
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = child.size(),
                .expected = failed ? 13u : keep
            } );

            for ( u32 i = 0; i < child.size(); ++i )
            {
                SYMSALA_CHECK_EQUAL( {
                    .actual = child[ i ],
                    .expected = i
                } );
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = records.size(),
                .expected = 13u
            } );

            if ( !failed )
            {
                succeeded = true;
                break;
            }

            child.push_back( 99 );
            SYMSALA_CHECK_EQUAL( {
                .actual = child.back(),
                .expected = 99u
            } );
        }

        SYMSALA_CHECK( succeeded );
    } );
}

SYMSALA_TEST( chunked_truncation_supports_nondefault_elements_and_throwing_copies )
{
    util::Chunked< CopyRecord, 4 > records;
    for ( u32 i = 0; i < 13; ++i )
        records.push_back( CopyRecord( i ) );

    auto child = records;
    {
        FailingRecordCopies fail;
        SYMSALA_CHECK_THROWS_AS( std::runtime_error, child.truncate( 5 ) );
    }

    SYMSALA_CHECK_EQUAL( {
        .actual = child.size(),
        .expected = 13u
    } );

    for ( u32 i = 0; i < 13; ++i )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = child[ i ].value,
            .expected = i
        } );
    }

    child.truncate( 5 );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.size(),
        .expected = 5u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = records.size(),
        .expected = 13u
    } );
}

SYMSALA_TEST( chunked_truncation_releases_removed_records_without_retaining_a_dead_suffix )
{
    util::Chunked< ref< u32 >, 4 > records;
    std::vector< std::weak_ptr< u32 > > lifetimes;

    for ( u32 i = 0; i < 13; ++i )
    {
        auto value = make_ref< u32 >( i );
        lifetimes.push_back( value );
        records.push_back( std::move( value ) );
    }

    auto child = records;
    records.clear();
    child.truncate( 5 );

    for ( u32 i = 0; i < 13; ++i )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = lifetimes[ i ].expired(),
            .expected = i >= 5
        } );
    }

    child.clear();
    for ( const auto &lifetime : lifetimes )
        SYMSALA_CHECK( lifetime.expired() );

    child.push_back( make_ref< u32 >( 42 ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = *child.back(),
        .expected = 42u
    } );
}

SYMSALA_TEST( chunked_initializer_lists_assign_share_and_clear_independently )
{
    util::Chunked< u32, 2 > records{ 1, 2, 3 };
    auto child = records;
    child = { 7, 8 };

    SYMSALA_CHECK_EQUAL( {
        .actual = records.size(),
        .expected = 3u
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.front(),
        .expected = 7u
    } );

    records.clear();
    SYMSALA_CHECK( records.empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.back(),
        .expected = 8u
    } );
}

SYMSALA_TEST( chunked_empty_truncation_reuses_private_capacity_without_sharing_empty_storage )
{
    util::Chunked< u32, 4 > records{ 1 };
    records.truncate( 0 );
    const auto snapshot = records;
    auto moved = std::move( records );
    SYMSALA_CHECK( records.empty() );
    PathAllocationProbe probe( 0 );
    for ( u32 i = 0; i < 10000; ++i )
    {
        moved.push_back( i );
        moved.truncate( 0 );
    }
    const auto allocations = probe.finish();
    SYMSALA_CHECK_EQUAL( {
        .actual = allocations.calls,
        .expected = 0u
    } );
    SYMSALA_CHECK( moved.empty() );
    SYMSALA_CHECK( snapshot.empty() );
    moved.push_back( 42 );
    SYMSALA_CHECK_EQUAL( {
        .actual = moved.back(),
        .expected = 42u
    } );
    SYMSALA_CHECK( snapshot.empty() );
}

} // namespace sala::sym::test
