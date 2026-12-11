#include "exec/fixture/enum_cache.hpp"
#include "fixture/combinations.hpp"

#include <array>


namespace sala::sym::test
{

using EnumKind = PredicateFoldFixture::Kind;

SYMSALA_CHECK_TYPE( const exec::EnumFoldAnalysis::Shape *,
    std::declval< exec::EnumFoldAnalysis & >().find( ProgramLocation{} ) );

SYMSALA_TEST( warmed_enumeration_cache_hits_do_not_allocate_or_copy_shape_vectors )
{
    const std::array counts = { 2u, 3u, 8u };

    for_subtests( combinations( pointer_widths, counts ), [ & ]( u32 bits, u32 count )
    {
        const EnumCacheCase cases[] = { { "recognized", EnumKind::Normal, count } };
        EnumCacheFixture f( bits, cases );
        const auto location = f.branch();
        const auto first = f.analysis.find( location );
        SYMSALA_CHECK( first );
        const auto expected = *first;
        auto result = first;

        PathAllocationProbe probe;
        for ( u32 i = 0; i < 256; ++i )
            result = f.analysis.find( location );
        const auto allocations = probe.finish();

        SYMSALA_CHECK( result );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.bytes,
            .expected = 0u
        } );
        EnumCacheFixture::check_shape( *result, expected );
    } );
}

SYMSALA_TEST( warmed_enumeration_cache_misses_are_nonallocating_and_remain_misses )
{
    const EnumCacheCase cases[] =
    {
        { "changed read", EnumKind::InvalidRead, 3 },
        { "side effect", EnumKind::Effect, 3 },
        { "too many constants", EnumKind::Normal, 9 },
    };

    for_subtests( combinations( pointer_widths, cases ),
        [ & ]( u32 bits, const EnumCacheCase &test )
    {
        EnumCacheFixture f( bits, view< EnumCacheCase >( &test, 1 ) );
        const auto location = f.branch();
        auto result = f.analysis.find( location );
        SYMSALA_CHECK( !result );
        PathAllocationProbe probe( 0 );
        for ( u32 i = 0; i < 256; ++i )
            result = f.analysis.find( location );
        const auto allocations = probe.finish();

        SYMSALA_CHECK( !result );
        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = 0u
        } );
    } );
}

SYMSALA_TEST( nonterminal_enumeration_lookups_do_not_poison_later_recognition )
{
    const std::array counts = { 2u, 3u, 8u };

    for_subtests( combinations( pointer_widths, counts ), [ & ]( u32 bits, u32 count )
    {
        const EnumCacheCase cases[] = { { "recognized", EnumKind::Normal, count } };
        EnumCacheFixture f( bits, cases );
        const auto location = f.branch();
        for ( u32 instruction = 0; instruction < location.instr; ++instruction )
            SYMSALA_CHECK( !f.analysis.find( { location.func, 0, instruction } ) );
        const auto result = f.analysis.find( location );
        SYMSALA_CHECK( result );
        SYMSALA_CHECK_EQUAL( {
            .actual = result->constants.size(),
            .expected = count
        } );
    } );
}

SYMSALA_TEST( enumeration_shape_borrows_survive_other_entry_population_and_repeated_lookups )
{
    const EnumCacheCase cases[] =
    {
        { "first", EnumKind::Normal, 2 },
        { "invalid read", EnumKind::InvalidRead, 3 },
        { "middle", EnumKind::Normal, 3 },
        { "side effect", EnumKind::Effect, 3 },
        { "last", EnumKind::Normal, 8 },
        { "another", EnumKind::Normal, 2 },
    };
    const std::array retained_entries = { 0u, 2u, 4u };

    for_subtests( combinations( pointer_widths, retained_entries ),
        [ & ]( u32 bits, u32 retained )
    {
        EnumCacheFixture f( bits, cases );
        const auto location = f.branch( retained );
        const auto *first = f.analysis.find( location );
        SYMSALA_CHECK( first );
        const auto expected = *first;
        const auto *constants = first->constants.data();
        const auto *skipped = first->skipped.data();
        const auto *reads = first->reads.data();

        for ( u32 i = 0; i < f.sites.size(); ++i )
        {
            const auto *shape = f.analysis.find( f.branch( i ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = shape != nullptr,
                .expected = cases[ i ].kind == EnumKind::Normal
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.analysis.find( location ),
                .expected = first
            } );
            EnumCacheFixture::check_shape( *first, expected );
        }

        PathAllocationProbe probe( 0 );
        for ( u32 round = 0; round < 128; ++round )
        {
            for ( u32 i = 0; i < f.sites.size(); ++i )
                (void) f.analysis.find( f.branch( i ) );
        }
        const auto allocations = probe.finish();
        SYMSALA_CHECK_EQUAL( {
            .actual = allocations.calls,
            .expected = 0u
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first->constants.data(),
            .expected = constants
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first->skipped.data(),
            .expected = skipped
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first->reads.data(),
            .expected = reads
        } );
        EnumCacheFixture::check_shape( *first, expected );
    } );
}

SYMSALA_TEST( invalid_enumeration_locations_preserve_bounds_checks_and_existing_borrows )
{
    for_subtests( combinations( pointer_widths ), [ & ]( u32 bits )
    {
        const EnumCacheCase cases[] = { { "recognized", EnumKind::Normal, 8 } };
        EnumCacheFixture f( bits, cases );
        const auto location = f.branch();
        const auto *first = f.analysis.find( location );
        SYMSALA_CHECK( first );
        const auto expected = *first;
        const auto &blocks = f.program.function( location.func ).basic_blocks();
        const ProgramLocation invalid_locations[] =
        {
            { u32( f.program.functions().size() ), 0, 0 },
            { location.func, u32( blocks.size() ), 0 },
            { location.func, 0, u32( blocks[ 0 ].instructions().size() ) },
        };
        for ( const auto invalid : invalid_locations )
            SYMSALA_CHECK_THROWS_AS( exc::Assert, f.analysis.find( invalid ) );

        const auto body = f.sites.front().first_body;
        SYMSALA_CHECK( !f.analysis.find( { location.func, body,
            u32( blocks[ body ].instructions().size() - 1 ) } ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.analysis.find( location ),
            .expected = first
        } );
        EnumCacheFixture::check_shape( *first, expected );
    } );
}

SYMSALA_TEST( copied_enumeration_analyses_own_independent_shapes_and_borrow_lifetimes )
{
    for_subtests( combinations( pointer_widths ), [ & ]( u32 bits )
    {
        const EnumCacheCase cases[] = { { "recognized", EnumKind::Normal, 8 } };
        EnumCacheFixture f( bits, cases );
        const auto location = f.branch();
        const auto *original = f.analysis.find( location );
        SYMSALA_CHECK( original );
        const auto expected = *original;
        {
            auto copy = f.analysis;
            const auto *borrowed = copy.find( location );
            SYMSALA_CHECK( borrowed );
            SYMSALA_CHECK( borrowed != original );
            SYMSALA_CHECK( borrowed->constants.data() != original->constants.data() );
            SYMSALA_CHECK( borrowed->skipped.data() != original->skipped.data() );
            SYMSALA_CHECK( borrowed->reads.data() != original->reads.data() );
            EnumCacheFixture::check_shape( *borrowed, expected );
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = f.analysis.find( location ),
            .expected = original
        } );
        EnumCacheFixture::check_shape( *original, expected );
    } );
}

} // namespace sala::sym::test
