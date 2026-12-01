#pragma once

#include "exec/query/queries.hpp"

#include <algorithm>
#include <array>
#include <unordered_map>
#include <vector>


namespace sala::sym::exec
{

inline bool path_mentions( view< Expr > path, const Expr &symbol )
{
    constexpr u64 budget = 1u << 16;
    std::vector< Expr > pending( path.begin(), path.end() );
    std::unordered_map< u64, std::vector< Expr > > seen;

    u64 work = 0;
    while ( !pending.empty() )
    {
        if ( ++work > budget )
        {
            throw EXEC_ERROR( "cannot prove opaque output-result"
                "replay independence: traversal limit" );
        }

        auto node = std::move( pending.back() );
        pending.pop_back();
        if ( node.identical( symbol ) )
            return true;

        auto &bucket = seen[ node.identity_hash() ];
        const bool visited = std::any_of( bucket.begin(), bucket.end(),
            [ & ]( const Expr &prior ) { return prior.identical( node ); } );

        if ( visited )
            continue;

        bucket.push_back( node );
        const auto count = node.child_count();

        if ( count == 0 && node.op() == Expr::Op::Unknown && node.is_bool() )
        {
            throw EXEC_ERROR( "cannot prove opaque output-result"
                " replay independence: unknown boolean node" );
        }
        if ( count > budget - work || pending.size() + count > budget )
        {
            throw EXEC_ERROR( "cannot prove opaque output-result replay"
                " independence: traversal limit" );
        }

        for ( u32 i = 0; i < count; ++i )
            pending.push_back( node.child( i ) );
    }

    return false;
}

inline bool opaque_result_independent( Expr::Context &ctx, Queries &queries,
    view< Expr > path, const Expr &symbol )
{
    if ( !path_mentions( path, symbol ) )
        return true;

    const auto condition = path.size() == 1
        ? path[ 0 ]
        : ctx.make( Expr::Op::And, path );
    const std::array from{ symbol };
    const std::array to{ ctx.fresh( "output_replay_check", symbol.sort() ) };
    const auto renamed = ctx.substitute( condition, from, to );

    const auto differs = queries.may_be_true( condition != renamed );
    if ( differs.is_failure() || !differs.has_value() )
        throw EXEC_ERROR( "cannot prove opaque output-result replay independence" );

    return !differs.value();
}

} // namespace sala::sym::exec
