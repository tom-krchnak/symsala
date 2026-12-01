#pragma once

#include <z3++.h>

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>


namespace sala::sym::smt
{

struct Z3ArrayReader
{
    explicit Z3ArrayReader( z3::context &context )
        : _ctx( context )
    {}

    z3::expr select( const z3::expr &array, const z3::expr &index ) const
    {
        if ( !index.is_numeral() )
            return z3::select( array, index );

        Z3_ast current = array;
        Z3_ast query = index;

        std::optional< Selection > owner;
        for ( unsigned work = 0; work < walk_budget; ++work )
        {
            if ( Z3_get_ast_kind( _ctx, current ) == Z3_QUANTIFIER_AST )
            {
                auto selected = select_lambda( current, query );
                if ( !selected )
                    break;

                if ( !binary_select( *selected ) )
                    return *selected;

                auto next_index = selected->arg( 1 );
                if ( !next_index.is_numeral() )
                    next_index = next_index.simplify();
                if ( !next_index.is_numeral() )
                    return *selected;

                owner = Selection{ std::move( *selected ), std::move( next_index ) };
                current = Z3_get_app_arg( _ctx, Z3_to_app( _ctx, owner->term ), 0 );
                query = owner->index;
                continue;
            }
            if ( !application( current, Z3_OP_STORE ) )
                break;

            const auto store = Z3_to_app( _ctx, current );
            const auto at = Z3_get_app_arg( _ctx, store, 1 );
            if ( Z3_is_eq_ast( _ctx, at, query ) )
                return z3::expr( _ctx, Z3_get_app_arg( _ctx, store, 2 ) );

            if ( !Z3_is_numeral_ast( _ctx, at ) )
                break;

            current = Z3_get_app_arg( _ctx, store, 0 );
        }

        return z3::select(
            z3::expr( _ctx, current ), z3::expr( _ctx, query ) );
    }

private:

    struct Selection
    {
        z3::expr term;
        z3::expr index;
    };

    struct BoundNode
    {
        Z3_ast ast;
        std::uint64_t depth;
    };

    struct ClosureProof
    {
        z3::expr root;
        bool closed;
    };

    z3::context &_ctx;

    mutable std::array< std::optional< ClosureProof >, 8 > _closed_arrays;
    mutable unsigned _next_closed_array = 0;

    static constexpr unsigned walk_budget = 1u << 16;
    static constexpr unsigned closure_budget = 1u << 20;


    bool application( Z3_ast node, Z3_decl_kind kind ) const
    {
        return Z3_get_ast_kind( _ctx, node ) == Z3_APP_AST
            && Z3_get_decl_kind( _ctx, Z3_get_app_decl( _ctx,
                Z3_to_app( _ctx, node ) ) ) == kind;
    }

    bool binary_select( Z3_ast node ) const
    {
        return application( node, Z3_OP_SELECT )
            && Z3_get_app_num_args( _ctx, Z3_to_app( _ctx, node ) ) == 2;
    }

    bool known_closed( Z3_ast node ) const
    {
        for ( const auto &proof : _closed_arrays )
        {
            if ( proof && proof->closed && Z3_ast( proof->root ) == node )
                return true;
        }

        return false;
    }

    bool visit_bound_node( BoundNode node, std::vector< BoundNode > &pending,
        unsigned work ) const
    {
        switch ( Z3_get_ast_kind( _ctx, node.ast ) )
        {
            case Z3_VAR_AST:
                return Z3_get_index_value( _ctx, node.ast ) < node.depth;

            case Z3_QUANTIFIER_AST:
            {
                if ( !Z3_is_lambda( _ctx, node.ast ) )
                    return false;

                pending.push_back( {
                    Z3_get_quantifier_body( _ctx, node.ast ),
                    node.depth + Z3_get_quantifier_num_bound( _ctx, node.ast )
                } );

                return true;
            }
            case Z3_APP_AST:
            {
                const auto app = Z3_to_app( _ctx, node.ast );
                const auto count = Z3_get_app_num_args( _ctx, app );
                const bool exhausted = count > closure_budget - work
                    || pending.size() + count > closure_budget;

                if ( exhausted )
                    return false;

                for ( unsigned i = 0; i < count; ++i )
                {
                    auto arg = Z3_get_app_arg( _ctx, app, i );
                    pending.push_back( { arg, node.depth } );
                }

                return true;
            }
            case Z3_NUMERAL_AST:
                return true;

            default:
                return false;
        }
    }

    bool closed_array( const z3::expr &root ) const
    {
        for ( const auto &proof : _closed_arrays )
        {
            if ( proof && Z3_ast( proof->root ) == Z3_ast( root ) )
                return proof->closed;
        }

        std::unordered_map< Z3_ast, std::uint64_t > seen;
        std::vector< BoundNode > pending{ { root, 0 } };

        bool closed = true;
        unsigned work = 0;
        while ( !pending.empty() )
        {
            if ( ++work > closure_budget )
            {
                closed = false;
                break;
            }

            const auto node = pending.back();
            pending.pop_back();

            const auto prior = seen.find( node.ast );
            if ( prior != seen.end() && prior->second <= node.depth )
                continue;

            if ( known_closed( node.ast ) )
                continue;

            seen.insert_or_assign( node.ast, node.depth );
            if ( !visit_bound_node( node, pending, work ) )
            {
                closed = false;
                break;
            }
        }

        _closed_arrays[ _next_closed_array ] = ClosureProof{ root, closed };
        _next_closed_array = ( _next_closed_array + 1 ) % _closed_arrays.size();

        return closed;
    }

    z3::expr substitute_branch( Z3_ast branch, Z3_ast query ) const
    {
        if ( binary_select( branch ) )
        {
            const auto app = Z3_to_app( _ctx, branch );
            const z3::expr array( _ctx, Z3_get_app_arg( _ctx, app, 0 ) );
            if ( closed_array( array ) )
            {
                const z3::expr index( _ctx, Z3_substitute_vars( _ctx,
                    Z3_get_app_arg( _ctx, app, 1 ), 1, &query ) );
                return z3::select( array, index );
            }
        }

        return z3::expr( _ctx, Z3_substitute_vars( _ctx, branch, 1, &query ) );
    }

    std::optional< z3::expr > select_lambda( Z3_ast array, Z3_ast query ) const
    {
        const bool single_binder = Z3_is_lambda( _ctx, array )
            && Z3_get_quantifier_num_bound( _ctx, array ) == 1;
        if ( !single_binder )
            return {};

        const auto body = Z3_get_quantifier_body( _ctx, array );
        if ( !application( body, Z3_OP_ITE ) )
            return {};

        const auto conditional = Z3_to_app( _ctx, body );
        const z3::expr guard( _ctx, Z3_substitute_vars( _ctx,
            Z3_get_app_arg( _ctx, conditional, 0 ), 1, &query ) );
        const auto condition = guard.simplify();
        if ( !condition.is_true() && !condition.is_false() )
            return {};

        return substitute_branch( Z3_get_app_arg( _ctx, conditional,
            condition.is_true() ? 1 : 2 ), query );
    }
};

} // namespace sala::sym::smt
