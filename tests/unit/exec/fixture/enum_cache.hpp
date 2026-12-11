#pragma once

#include "exec/fixture/predicate_fold.hpp"
#include "exec/fixture/path_allocations.hpp"

#include <vector>


namespace sala::sym::test
{

struct EnumCacheCase
{
    const char *name;
    PredicateFoldFixture::Kind kind;
    u32 count;
};

struct EnumCacheFixture
{
    static std::vector< PredicateFoldFixture::Shape > populate(
        PredicateFoldFixture &source, view< EnumCacheCase > cases )
    {
        std::vector< PredicateFoldFixture::Shape > sites;
        for ( const auto &test : cases )
            sites.push_back( source.enumeration( test.kind, test.count ) );

        return sites;
    }

    EnumCacheFixture( u32 bits, view< EnumCacheCase > cases )
        : source( bits )
        , sites( populate( source, cases ) )
        , program( source.program )
        , analysis( program )
    {}

    EnumCacheFixture( const EnumCacheFixture & ) = delete;
    EnumCacheFixture &operator=( const EnumCacheFixture & ) = delete;
    EnumCacheFixture( EnumCacheFixture && ) = delete;
    EnumCacheFixture &operator=( EnumCacheFixture && ) = delete;

    ProgramLocation branch( u32 index = 0 ) const
    {
        return source.branch( sites.at( index ) );
    }

    static void check_shape( const exec::EnumFoldAnalysis::Shape &actual,
        const exec::EnumFoldAnalysis::Shape &expected )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.source,
            .expected = expected.source
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.destination,
            .expected = expected.destination
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.join,
            .expected = expected.join
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.cost,
            .expected = expected.cost
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.constants,
            .expected = expected.constants
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.skipped,
            .expected = expected.skipped
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.reads.size(),
            .expected = expected.reads.size()
        } );

        for ( u32 i = 0; i < actual.reads.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.reads[ i ].pointer,
                .expected = expected.reads[ i ].pointer
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.reads[ i ].bytes,
                .expected = expected.reads[ i ].bytes
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = actual.reads[ i ].instruction,
                .expected = expected.reads[ i ].instruction
            } );
        }
    }

    PredicateFoldFixture source;
    std::vector< PredicateFoldFixture::Shape > sites;
    Program program;
    exec::EnumFoldAnalysis analysis;
};

} // namespace sala::sym::test
