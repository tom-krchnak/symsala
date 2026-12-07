#pragma once

#include "exec/state.hpp"
#include "exec/query/result.hpp"
#include "utils/expected.hpp"

namespace sala::sym::exec
{

struct Queries;

template< typename T >
struct MemoryOutcome
{
    State *state;
    Expr guard;
    util::expected< T, Terminal::Error > result;
};

template< typename T >
using MemoryOutcomes = std::vector< MemoryOutcome< T > >;

struct MemoryAccess
{
    MemoryAccess( const Program &, const ExecConfig &, Expr::Context &,
        StateManager &, Queries & );

    ~MemoryAccess() = default;

    Expr null_ptr() const
    {
        return _memory->null_ptr();
    }

    mem::State initial() const
    {
        return _memory->initial();
    }

    mem::State fork( const mem::State &state ) const
    {
        return _memory->fork( state );
    }

    void retire_scope( State &, mem::ScopeId );
    void retire_frame( State & );
    MemoryOutcomes< Unit > restore_stack( State &, const Expr &token );

    MemoryOutcomes< Expr > allocate_heap( State &, const mem::AllocRequest & );
    // A true force_null guard returns NULL without creating a heap object
    // (e.g. calloc overflow or a size not divisible by the requested alignment).
    MemoryOutcomes< Expr > allocate_heap( State &, const mem::AllocRequest &,
        const Expr &force_null );
    bool allocate_stack_batch( State &, mem::ScopeId, view< u64 > sizes,
        std::vector< Expr > &addresses );
    bool allocate_stack_batch( State &, mem::ScopeId, view< u64 > sizes,
        std::vector< u64 > &addresses );
    MemoryOutcomes< mem::Allocation > allocate( State &, const mem::AllocRequest & );
    MemoryOutcomes< mem::Allocation > allocate( State &,
        const mem::AllocRequest &, const Expr &overflow );
    MemoryOutcomes< Expr > reallocate( State &, const Expr &, const Expr & );
    MemoryOutcomes< Unit > symbolize( State &, const Expr &, const Expr & );
    MemoryOutcomes< Expr > load( State &, const Expr &, u64 bytes );
    MemoryOutcomes< Expr > load( State &, const Expr &, const mem::LoadSpec & );
    MemoryOutcomes< Unit > store( State &, const Expr &, u64 bytes, const Expr & );
    MemoryOutcomes< Unit > store( State &, const Expr &,
        const Expr &, const mem::StoreSpec & );

    opt< Expr > probe_load( const State &, const Expr &, u64 bytes );
    opt< mem::State > probe_store( const State &, const Expr &, u64 bytes, const Expr & );

    MemoryOutcomes< Unit > deallocate( State &, const Expr & );
    MemoryOutcomes< Unit > copy( State &, const Expr &, const Expr &,
        const Expr &, mem::OverlapPolicy );
    MemoryOutcomes< Unit > fill( State &, const Expr &, const Expr &, const Expr & );

    QueryResult< bool > prove_on_path( const State &, const Expr & );

    Expr::Context &ctx() const
    {
        return _memory->expr_ctx();
    }

    TargetLayout layout() const
    {
        return _memory->layout();
    }

private:

    const ExecConfig &_config;
    ptr< mem::Memory > _memory;
    StateManager &_states;
    Queries &_queries;


    template< typename T >
    MemoryOutcomes< T > select( State &, mem::Memory::Step< T > );

    mem::Memory::Step< Expr > allocation_policy(
        const State &, mem::Memory::Step< Expr > );

    Expr store_address( const State &, const Expr &,
        const Expr &, const mem::StoreSpec & );

    mem::LoadSpec load_spec( u64 bytes ) const;
    mem::StoreSpec store_spec( u64 bytes ) const;
};

} // namespace sala::sym::exec
