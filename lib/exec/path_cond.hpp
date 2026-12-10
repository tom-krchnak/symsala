#pragma once

#include "core/error.hpp"
#include "core/types.hpp"
#include "expr/expr.hpp"
#include "utils/iter.hpp"

#include <algorithm>
#include <unordered_set>
#include <utility>
#include <vector>


namespace sala::sym::exec
{

struct PathCond
{
    PathCond() = default;
    PathCond( const PathCond & ) = default;
    PathCond( PathCond && ) noexcept = default;

    PathCond &operator=( PathCond other ) noexcept
    {
        std::swap( _context, other._context );
        _constraints.swap( other._constraints );
        _entailed.swap( other._entailed );
        _indexed.swap( other._indexed );
        std::swap( _feasible, other._feasible );

        return *this;
    }

    void add( const Expr &constraint )
    {
        ASSERT( constraint.valid(), "invalid path constraint" );
        ASSERT( constraint.is_bool(), "path constraint must be boolean" );
        ASSERT( !_context || _context == &constraint.ctx(),
            "path constraint belongs to a different context" );

        if ( !constraint.is_true() )
        {
            const auto [entry, inserted] = _indexed.insert( constraint );
            if ( inserted )
            {
                try
                {
                    _constraints.push_back( constraint );
                    _feasible = false;
                }
                catch ( ... )
                {
                    _indexed.erase( entry );
                    throw;
                }
            }
        }

        _context = &constraint.ctx();
    }

    auto begin() const { return _constraints.begin(); }
    auto end() const { return _constraints.end(); }

    view< Expr > constraints() const { return _constraints; }

    bool known_feasible() const { return _feasible; }

    opt< bool > known_truth( const Expr &expr ) const
    {
        ASSERT( expr.valid() && expr.is_bool(), "truth query must be boolean" );
        ASSERT( !_context || _context == &expr.ctx(),
            "truth query belongs to a different context" );

        if ( expr.is_true() )
            return true;
        if ( expr.is_false() )
            return false;

        if ( const auto value = known_literal( expr ) )
            return value;
        if ( expr.op() != Expr::Op::And )
            return {};

        const auto count = expr.child_count();
        bool all_true = count <= lookup_limit;
        for ( u32 i = 0; i < count && i < lookup_limit; ++i )
        {
            const auto value = known_literal( expr.child( i ) );
            if ( value && !*value )
                return false;

            if ( !value )
                all_true = false;
        }

        return all_true ? opt< bool >{ true } : opt< bool >{};
    }

private:

    friend struct Queries;
    friend struct BranchTransitions;
    friend struct MemoryTransitions;

    void add_feasible( const Expr &constraint )
    {
        add( constraint );
        _feasible = true;
    }

    static constexpr u32 lookup_limit = 8;

    void remember_entailed( const Expr &guard )
    {
        ASSERT( known_feasible(), "entailed branch guard requires a feasible path" );
        ASSERT( guard.valid() && guard.is_bool(), "branch guard must be boolean" );
        ASSERT( !_context || _context == &guard.ctx(),
            "branch guard belongs to a different context" );

        if ( _entailed.size() == lookup_limit )
            _entailed.erase( _entailed.begin() );

        _entailed.push_back( guard );
        _context = &guard.ctx();
    }

    static opt< bool > matches( const Expr &term, const Expr &fact )
    {
        if ( term.identical( fact ) )
            return true;

        if ( term.op() == Expr::Op::Not )
        {
            if ( term.child( 0 ).identical( fact ) )
                return false;
        }

        if ( fact.op() == Expr::Op::Not )
        {
            if ( term.identical( fact.child( 0 ) ) )
                return false;
        }

        return {};
    }

    opt< bool > known_literal( const Expr &expr ) const
    {
        if ( expr.is_true() )
            return true;
        if ( expr.is_false() )
            return false;

        for ( const auto &fact : util::reversed( _entailed ) )
        {
            if ( const auto value = matches( expr, fact ) )
                return value;
        }

        const auto limit = std::min< u64 >( _constraints.size(), lookup_limit );
        const auto recent = constraints().last( limit );

        for ( const auto &fact : util::reversed( recent ) )
        {
            if ( const auto value = matches( expr, fact ) )
                return value;

            if ( fact.op() != Expr::Op::And )
                continue;

            const auto count = fact.child_count();
            for ( u32 i = 0; i < count && i < lookup_limit; ++i )
            {
                if ( const auto value = matches( expr, fact.child( i ) ) )
                    return value;
            }
        }

        return {};
    }

    struct ExprHash
    {
        std::size_t operator()( const Expr &expr ) const
        {
            return expr.identity_hash();
        }
    };
    struct ExprEqual
    {
        bool operator()( const Expr &lhs, const Expr &rhs ) const
        {
            return lhs.identical( rhs );
        }
    };

    Expr::Context *_context = nullptr;
    std::vector< Expr > _constraints;

    // recent consequences of _constraints
    // inherited on fork, never asserted to the solver.
    std::vector< Expr > _entailed;

    mutable bool _feasible = true;
    std::unordered_set< Expr, ExprHash, ExprEqual > _indexed;
};

} // namespace sala::sym::exec
