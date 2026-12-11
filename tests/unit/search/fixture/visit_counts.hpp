#pragma once

#include "framework.hpp"
#include "search/visit_counts.hpp"

#include <map>


namespace sala::sym::test
{

struct VisitCountsOracle
{
    explicit VisitCountsOracle( u64 limit ) : counts( limit ) {}

    void observe( u64 id )
    {
        const auto rank = static_cast< u64 >( expected.size() ) + 1;
        auto &visit = expected.try_emplace( id,
            search::VisitCounts::Visit{ rank, 0 } ).first->second;

        counts.observe( id );
        ++visit.count;
    }

    void check( u64 id ) const
    {
        const auto found = expected.find( id );
        const auto visit = found == expected.end()
            ? search::VisitCounts::Visit{} : found->second;
        const auto actual = counts.get( id );

        SYMSALA_CHECK_EQUAL( {
            .actual = actual.first_rank,
            .expected = visit.first_rank
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual.count,
            .expected = visit.count
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = counts.size(),
            .expected = expected.size()
        } );
    }

    search::VisitCounts counts;
    std::map< u64, search::VisitCounts::Visit > expected;
};

} // namespace sala::sym::test
