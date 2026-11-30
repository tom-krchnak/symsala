#pragma once

#include "exec/mem/memory.hpp"


namespace sala::sym::exec
{

struct MemoryTransitions
{
    MemoryTransitions( StateManager &, Queries & );

    template< typename T >
    MemoryOutcomes< T > apply( State &state, mem::Memory::Step< T > step )
    {
        if ( step.size() == 1 && step[ 0 ].is_success()
                && certified_unconditional( state, step[ 0 ].guard ) )
        {
            Case arm{ step[ 0 ].guard, 0, {} };
            MemoryOutcomes< T > outcomes;
            outcomes.push_back( install_outcome( state, arm, step ) );
            return outcomes;
        }

        auto cases = select_cases( state, describe_step( step ) );
        if ( cases.empty() )
        {
            _states.set_status( state, State::Status::Infeasible );
            return {};
        }

        const auto successors = fork_states( state, cases );

        MemoryOutcomes< T > outcomes;
        for ( u64 i = 0; i < cases.size(); ++i )
            outcomes.push_back( install_outcome( *successors[ i ], cases[ i ], step ) );

        return outcomes;
    }

private:

    struct Case
    {
        Expr guard;
        u64 index;
        opt< Terminal::Error > error;
    };

    using Cases = std::vector< Case >;

    StateManager &_states;
    Queries &_queries;


    bool certified_unconditional( const State &, const Expr & ) const;
    static void check_cases( const State &, const Cases &, Expr::Context & );
    static void add_uncovered( Cases &, Expr::Context & );
    static const Case &select_original( const Cases & );

    Cases check_feasibility( Cases, const PathCond & );
    Cases select_cases( const State &, Cases );
    std::vector< State * > fork_states( State &, const Cases & );

    template< typename T >
    static Cases describe_step( const mem::Memory::Step< T > &step )
    {
        Cases cases;
        for ( u64 i = 0; i < step.size(); ++i )
        {
            const auto &outcome = step[ i ];
            Case arm{ outcome.guard, i, {} };
            if ( outcome.is_error() )
                arm.error = outcome.error();

            cases.push_back( std::move( arm ) );
        }

        return cases;
    }

    template< typename T >
    static MemoryOutcome< T > install_outcome(
        State &state, Case &arm, mem::Memory::Step< T > &step )
    {
        if ( arm.error )
            return { &state, arm.guard, util::unexpected{ std::move( *arm.error ) } };

        auto &outcome = step[ arm.index ];
        state.path_cond.add_feasible( arm.guard );
        state.mem = std::move( outcome.state() );

        return { &state, arm.guard, std::move( outcome.value() ) };
    }
};

} // namespace sala::sym::exec
