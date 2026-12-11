#include "fixture/combinations.hpp"
#include "mem/fixture/scope_index.hpp"

#include <limits>
#include <random>
#include <stdexcept>


namespace sala::sym::test
{

SYMSALA_TEST( scope_index_visits_only_the_requested_scope )
{
    const std::array histories = { 0u, 32u, 8192u };

    for_subtests( combinations( histories ), [ & ]( const u32 history )
    {
        ScopeIndexFixture f;
        for ( u32 i = 0; i < history; ++i )
        {
            f.append( {}, i );
            f.append( mem::ScopeId( i ) + 10, i );
        }

        f.append( 0, history );
        f.append( 7, history + 1 );
        f.append( 0, history + 2 );

        auto sibling = f;
        const auto retired = f.retire( 0 );

        SYMSALA_CHECK_EQUAL( {
            .actual = retired,
            .expected = ( std::vector< std::size_t >{ history, history + 2 } )
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = sibling.retire( 0 ),
            .expected = retired
        } );
        SYMSALA_CHECK( f.retire( 0 ).empty() );
        SYMSALA_CHECK( f.retire( std::numeric_limits< mem::ScopeId >::max() ).empty() );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.retire( 7 ),
            .expected = ( std::vector< std::size_t >{ history + 1 } )
        } );
    } );
}

SYMSALA_TEST( scope_index_forks_and_scope_reuse_are_isolated )
{
    ScopeIndexFixture parent;
    parent.append( 0, 1 );
    parent.append( 7, 2 );
    parent.append( 0, 3 );
    auto child = parent;
    child.append( 0, 4 );

    SYMSALA_CHECK_EQUAL( {
        .actual = parent.retire( 0 ),
        .expected = ( std::vector< std::size_t >{ 1, 3 } )
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.retire( 0 ),
        .expected = ( std::vector< std::size_t >{ 1, 3, 4 } )
    } );
    parent.append( 0, 5 );
    SYMSALA_CHECK_EQUAL( {
        .actual = parent.retire( 0 ),
        .expected = ( std::vector< std::size_t >{ 5 } )
    } );
    SYMSALA_CHECK( child.retire( 0 ).empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = parent.retire( 7 ),
        .expected = ( std::vector< std::size_t >{ 2 } )
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.retire( 7 ),
        .expected = ( std::vector< std::size_t >{ 2 } )
    } );
}

SYMSALA_TEST( scope_index_rolls_back_a_failed_record_append )
{
    ScopeIndexFixture f;
    f.append( 7, 1 );
    const auto fail = [] { throw std::runtime_error( "append failed" ); };

    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        f.index.append( 7, 2, fail ) );
    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        f.index.append( 8, 3, fail ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.retire( 7 ),
        .expected = ( std::vector< std::size_t >{ 1 } )
    } );
    SYMSALA_CHECK( f.retire( 8 ).empty() );
    f.append( 8, 4 );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.retire( 8 ),
        .expected = ( std::vector< std::size_t >{ 4 } )
    } );
}

SYMSALA_TEST( scope_index_keeps_membership_after_failed_retirement )
{
    ScopeIndexFixture f;
    f.append( 7, 1 );
    f.append( 7, 2 );

    SYMSALA_CHECK_THROWS_AS( std::runtime_error,
        f.index.retire( 7, []( const std::size_t record )
        {
            if ( record == 2 )
                throw std::runtime_error( "retirement failed" );
        } ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.retire( 7 ),
        .expected = ( std::vector< std::size_t >{ 1, 2 } )
    } );
    SYMSALA_CHECK( f.retire( 7 ).empty() );
}

SYMSALA_TEST( scope_index_matches_an_oracle_across_extreme_keys_and_forks )
{
    const std::array seeds = { u64( 1 ), u64( 0x5c0fee ) };
    const std::array scopes = { mem::ScopeId( 0 ), mem::ScopeId( 1 ),
        mem::ScopeId( 2 ), mem::ScopeId( 7 ), mem::ScopeId( 1 ) << 32,
        mem::ScopeId( 1 ) << 63, std::numeric_limits< mem::ScopeId >::max() };

    for_subtests( combinations( seeds ), [ & ]( const u64 seed )
    {
        std::mt19937_64 random( seed );
        std::array< ScopeIndexOracle, 3 > branches;
        for ( std::size_t step = 0; step < 512; ++step )
        {
            const auto selected = random() % branches.size();
            auto &branch = branches[ selected ];
            const auto scope = scopes[ random() % scopes.size() ];

            switch ( random() % 3 )
            {
                case 0:
                    branch.actual.append( scope, step );
                    branch.expected[ scope ].push_back( step );
                    break;
                case 1:
                {
                    const auto found = branch.expected.find( scope );
                    const auto expected = found == branch.expected.end()
                        ? std::vector< std::size_t >{} : found->second;
                    SYMSALA_CHECK_EQUAL( {
                        .actual = branch.actual.retire( scope ),
                        .expected = expected
                    } );
                    branch.expected.erase( scope );
                    break;
                }
                case 2:
                    branches[ ( selected + 1 ) % branches.size() ] = branch;
                    break;
            }
        }
    } );
}

SYMSALA_TEST( indexed_retirement_preserves_history_through_promotion_and_forks )
{
    using Promotion = IndexedRetireFixture::Promotion;
    const std::array promotions = { Promotion::Never,
        Promotion::BeforeRetirement, Promotion::AfterRetirement };
    const std::array sizes = { 0u, 1u };

    for_subtests( combinations( pointer_widths, promotions, sizes ),
        [ & ]( const u32 bits, const Promotion promotion, const u32 bytes )
    {
        IndexedRetireFixture f( bits );
        const auto first = f.uninitialized_stack( bytes, 0 );
        const auto heap = f.accept( f.state, f.memory.allocate( std::move( f.state ),
            mem::AllocRequest{ .size = f.pointer( 1 ), .scope = 0 } ) ).base;

        const auto other = f.uninitialized_stack( 1, 7 );
        const auto last = f.uninitialized_stack( bytes, 0 );
        const auto global = f.accept( f.state, f.memory.allocate( std::move( f.state ),
            mem::AllocRequest{ .size = f.pointer( 1 ),
                .duration = mem::StorageDuration::Global, .scope = 0 } ) ).base;
        if ( promotion == Promotion::BeforeRetirement )
            f.promote();

        f.retire_scope( 0 );
        f.retire_scope( 0 );
        if ( promotion == Promotion::AfterRetirement )
            f.promote();

        const auto fresh = f.uninitialized_stack( 1, 0 );
        auto child = f.memory.fork( f.state );
        child = f.memory.retire_scope( std::move( child ), 0 );

        f.check_live( f.state, first, false );
        f.check_live( f.state, last, false );
        f.check_live( f.state, fresh, true );
        f.check_live( child, fresh, false );
        f.check_live( child, other, true );
        f.check_live( child, heap, true );
        f.check_live( child, global, true );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.allocator( std::as_const( child ) ).size(),
            .expected = 6u
        } );

        f.retire_scope( 7 );
        f.check_live( f.state, other, false );
        f.check_live( child, other, true );
        f.check_live( f.state, fresh, true );
    } );
}

} // namespace sala::sym::test
