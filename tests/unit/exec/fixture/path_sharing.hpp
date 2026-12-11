#pragma once

#include "exec/fixture/query_failure.hpp"
#include "exec/fixture/path_allocations.hpp"
#include "exec/state.hpp"


namespace sala::sym::test
{

enum class PathHash { Native, Zero, Maximum, SingleBit };

inline std::function< u64( u64 ) > path_hash_mapping( PathHash mode )
{
    switch ( mode )
    {
        case PathHash::Native: return {};
        case PathHash::Zero: return []( u64 ) { return u64( 0 ); };
        case PathHash::Maximum: return []( u64 ) { return ~u64( 0 ); };
        case PathHash::SingleBit: return []( u64 hash )
            { return u64( 1 ) << ( hash % 64 ); };
    }

    UNREACHABLE();
}

struct PathSharingFixture : QueryFailureFixture
{
    explicit PathSharingFixture( u32 length,
        std::function< u64( u64 ) > remap = {} )
    {
        faults.remap_hash = std::move( remap );
        symbols.reserve( length );

        for ( u32 i = 0; i < length; ++i )
        {
            symbols.push_back( ctx.fresh( "constraint", ctx.bool_sort() ) );
            path.add( symbols.back() );
        }
    }

    void check_prefix( const exec::PathCond &image, bool extended = false )
    {
        const auto constraints = image.constraints();
        SYMSALA_CHECK_EQUAL( {
            .actual = constraints.size(),
            .expected = symbols.size() + ( extended ? 1 : 0 ),
        } );

        for ( u64 i = 0; i < symbols.size(); ++i )
            SYMSALA_CHECK( constraints[ i ].identical( symbols[ i ] ) );
        if ( extended )
            SYMSALA_CHECK( constraints.back().identical( guard ) );
    }

    std::vector< Expr > symbols;
    exec::PathCond path;
    Expr guard = ctx.fresh( "extension", ctx.bool_sort() );
};

} // namespace sala::sym::test
