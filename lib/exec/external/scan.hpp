#pragma once

#include "exec/external/step.hpp"
#include "exec/branch/transitions.hpp"
#include "exec/mem/memory.hpp"
#include "expr/context.hpp"
#include "smt/error.hpp"


namespace sala::sym::exec::external
{

struct Stepper
{
    Stepper( MemoryAccess &memory, StateManager &states, Queries &queries )
        : _memory( memory )
        , _ctx( memory.ctx() )
        , _branches( states, queries )
    {}

    eval::Outcomes step( State & );

private:

    MemoryAccess &_memory;
    Expr::Context &_ctx;
    BranchTransitions _branches;
    eval::Outcomes _outcomes;


    void dispatch( State & );
    void resume( State & );
    void fail( State &, Terminal::Error, Expr guard );

    template< typename Action >
    void attempt( State &, Action && );

    void output_step( State & );
    void output_string( State & );
    void output_conversion( State &, const Expr & );
    void output_argument_conversion( State &, const Expr & );
    void output_integer_argument( State & );
    void output_string_argument( State & );
    void output_count( State &, const Expr & );
    void output_finish( State & );

    void compare_step( State & );
    void compare_check( State & );
    void compare_read( State & );
    void compare_finish( State & );

    void string_step( State & );
    void substring_step( State & );
    void substring_needle( State &, const Expr &needle );
    void substring_match( State &, const Expr &needle, const Expr &byte );
    void substring_mismatch( State &, const Expr &byte );

    void copy_step( State & );
    void copy_read( State & );
    void copy_source_byte( State &, const Expr & );
    void copy_source_done( State &, u64 bytes );
    void copy_prepare( State & );
    void copy_overlap( State & );
    void copy_write( State & );
    void copy_emit( State & );
    void copy_store( State &, const Expr & );

    void scan_next( State &, bool matched = false );
    void scan_finish( State &, u64 bytes, const Expr & );

    template< typename False, typename True >
    void scan_branch( State &, const Expr &, False &&, True && );

    template< typename Action >
    void scan_load( State &, const Expr &, u64 offset, Action && );
};

template< typename Action >
void Stepper::attempt( State &state, Action &&action )
{
    try
    {
        action();
    }
    catch ( const exc::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.TRUE );
    }
    catch ( const smt::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.TRUE );
    }
    catch ( const smt::BackendFailure &error )
    {
        fail( state, mem::SolverFailure( error.what() ), _ctx.TRUE );
    }
}

template< typename False, typename True >
void Stepper::scan_branch( State &state,
    const Expr &condition, False &&no, True &&yes )
{
    for ( auto &arm : _branches.apply( state, { condition, 0, 1 } ) )
    {
        if ( arm.failure )
            fail( *arm.state, std::move( *arm.failure ), std::move( arm.guard ) );
        else
        {
            attempt( *arm.state, [ & ]
            {
                if ( arm.block == 0 )
                    no( *arm.state );
                else
                    yes( *arm.state );
            } );
        }
    }
}

template< typename Action >
void Stepper::scan_load( State &state,
    const Expr &base, u64 offset, Action &&action )
{
    ASSERT( offset <= _memory.layout().max() );

    const auto room = _ctx.bv_val( _memory.layout().max() - offset,
        _memory.layout().ptr_bits );

    scan_branch( state, ule( base, room ),
        [ & ]( State &wrapped )
        {
            fail( wrapped, mem::OutOfBounds(
                "string scan wraps the address space" ), _ctx.TRUE );
        },
        [ & ]( State &valid )
        {
            const auto address = base + _ctx.bv_val( offset, _memory.layout().ptr_bits );
            for ( auto &arm : _memory.load( valid, address, 1 ) )
            {
                if ( !arm.result.has_value() )
                    fail( *arm.state, std::move( arm.result.error() ), std::move( arm.guard ) );
                else
                    attempt( *arm.state, [ & ] { action( *arm.state, arm.result.value() ); } );
            }
        } );
}

} // namespace sala::sym::exec::external
