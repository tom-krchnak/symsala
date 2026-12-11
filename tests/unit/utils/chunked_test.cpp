#include "framework.hpp"
#include "fixture/chunked.hpp"
#include "fixture/combinations.hpp"
#include "utils/chunked.hpp"

#include <type_traits>

namespace sala::sym::test
{

SYMSALA_TEST( directory_copies_are_nonallocating )
{
    using Records = util::Chunked< CopyRecord, 4 >;

    SYMSALA_CHECK( std::is_nothrow_copy_constructible_v< Records > );
    SYMSALA_CHECK( std::is_nothrow_copy_assignable_v< Records > );
}

SYMSALA_TEST( shared_chunks )
{
    util::Chunked< CopyRecord, 4 > parent;
    for ( unsigned i = 0; i < 10; ++i )
        parent.push_back( CopyRecord( i ) );

    CopyRecord::copies = 0;
    auto child = parent;
    SYMSALA_CHECK( CopyRecord::copies == 0 );
    SYMSALA_CHECK( &parent[ 0 ] == &child[ 0 ] );
    child.mutate( 5 ).value = 100;
    SYMSALA_CHECK( CopyRecord::copies == 4 );
    SYMSALA_CHECK( parent[ 5 ].value == 5 );
    SYMSALA_CHECK( child[ 5 ].value == 100 );
    SYMSALA_CHECK( &parent[ 0 ] == &child[ 0 ] );
    SYMSALA_CHECK( &parent[ 8 ] == &child[ 8 ] );

    child.push_back( CopyRecord( 10 ) );
    SYMSALA_CHECK( CopyRecord::copies == 6 );
    SYMSALA_CHECK( parent.size() == 10 );
    SYMSALA_CHECK( child.size() == 11 );

    unsigned i = 0;
    for ( const auto &record : parent )
        SYMSALA_CHECK( record.value == i++ );

    SYMSALA_CHECK( i == 10 );
}

SYMSALA_TEST( boundary_append )
{
    util::Chunked< CopyRecord, 4 > parent;
    for ( unsigned i = 0; i < 8; ++i )
        parent.push_back( CopyRecord( i ) );

    auto child = parent;
    CopyRecord::copies = 0;

    child.push_back( CopyRecord( 8 ) );
    SYMSALA_CHECK( CopyRecord::copies == 0 );
    SYMSALA_CHECK( &parent.back() == &child[ 7 ] );

    parent.push_back( CopyRecord( 99 ) );
    SYMSALA_CHECK( child.back().value == 8 );
    SYMSALA_CHECK( parent.back().value == 99 );
}

SYMSALA_TEST( assignment_and_move )
{
    util::Chunked< unsigned, 2 > parent;
    parent.push_back( 1 );
    parent.push_back( 2 );
    util::Chunked< unsigned, 2 > child;
    child.push_back( 99 );
    child = parent;

    child.mutate( 0 ) = 3;
    SYMSALA_CHECK( parent.front() == 1 );

    child = child;
    SYMSALA_CHECK( child.front() == 3 );

    auto moved = std::move( child );
    SYMSALA_CHECK( moved.size() == 2 );
    SYMSALA_CHECK( child.empty() );

    child.push_back( 4 );
    parent = std::move( moved );
    SYMSALA_CHECK( parent.front() == 3 );
    SYMSALA_CHECK( moved.empty() );
    SYMSALA_CHECK( child.front() == 4 );
}

SYMSALA_TEST( directory_sharing_preserves_independent_appends_and_mutations )
{
    const std::array counts = { 0u, 1u, 4u, 5u, 8u, 9u };

    for_subtests( combinations( counts ), [ & ]( const unsigned count )
    {
        util::Chunked< CopyRecord, 4 > parent;
        for ( unsigned i = 0; i < count; ++i )
            parent.push_back( CopyRecord( i ) );

        CopyRecord::copies = 0;
        auto left = parent;
        auto right = left;
        SYMSALA_CHECK_EQUAL( {
            .actual = CopyRecord::copies,
            .expected = 0u
        } );

        left.push_back( CopyRecord( 100 ) );
        right.push_back( CopyRecord( 200 ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = parent.size(),
            .expected = count
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = left.back().value,
            .expected = 100u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = right.back().value,
            .expected = 200u
        } );
        if ( count )
        {
            parent.mutate( count - 1 ).value = 300;
            SYMSALA_CHECK_EQUAL( {
                .actual = left[ count - 1 ].value,
                .expected = count - 1
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = right[ count - 1 ].value,
                .expected = count - 1
            } );
        }

        const auto snapshot = left;
        const auto first = snapshot.front().value;
        left.mutate( 0 ).value = 400;
        SYMSALA_CHECK_EQUAL( {
            .actual = snapshot.front().value,
            .expected = first
        } );
    } );
}

SYMSALA_TEST( failed_detach )
{
    util::Chunked< CopyRecord, 4 > parent;
    parent.push_back( CopyRecord( 7 ) );
    auto child = parent;
    CopyRecord::fail = true;

    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        child.push_back( CopyRecord( 8 ) ) );
    CopyRecord::fail = false;

    SYMSALA_CHECK( child.size() == 1 );
    SYMSALA_CHECK( &child[ 0 ] == &parent[ 0 ] );

    child.push_back( CopyRecord( 8 ) );
    SYMSALA_CHECK( child.size() == 2 );
    SYMSALA_CHECK( parent.size() == 1 );
}

} // namespace sala::sym::test
