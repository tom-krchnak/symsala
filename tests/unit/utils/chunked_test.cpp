#include "framework.hpp"
#include "fixture/chunked.hpp"
#include "utils/chunked.hpp"

namespace sala::sym::test
{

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
