#pragma once

#include "exec/mem/memory.hpp"


namespace sala::sym::exec
{

namespace memory_detail
{

struct Case
{
    Expr guard;
    u64 index;
    opt< Terminal::Error > error;
};

using Cases = std::vector< Case >;

void check_cases( const State &, const Cases &, Expr::Context & );
void add_uncovered( Cases &, Expr::Context & );
const Case &select_original( const Cases & );

Cases check_feasibility( Cases, const PathCond &, Queries & );
Cases select_cases( const State &, Cases, Queries & );
std::vector< State * > fork_states( State &, const Cases &, StateManager & );

template< typename T >
Cases describe_step( const mem::Memory::Step< T > &step )
{
    Cases cases;
    for ( u64 i = 0; i < step.size(); ++i )
    {
        const auto &outcome = step[ i ];
        Case arm{ outcome.guard, i, {} };
        if ( outcome.is_fault() )
            arm.error = outcome.fault();
        else if ( outcome.is_incomplete() )
            arm.error = outcome.incomplete();

        cases.push_back( std::move( arm ) );
    }

    return cases;
}

template< typename T >
MemoryOutcome< T > install_outcome(
    State &state, Case &arm, mem::Memory::Step< T > &step )
{
    if ( arm.error )
        return { &state, arm.guard, util::unexpected{ std::move( *arm.error ) } };

    auto &outcome = step[ arm.index ];
    state.path_cond.add( arm.guard );
    state.mem = std::move( outcome.state() );

    return { &state, arm.guard, std::move( outcome.value() ) };
}

} // namespace memory_detail

template< typename T >
MemoryOutcomes< T > memory_outcomes( State &state, mem::Memory::Step< T > step,
    StateManager &states, Queries &queries )
{
    auto cases = memory_detail::select_cases( state, memory_detail::describe_step( step ), queries );
    if ( cases.empty() )
    {
        state.status = State::Status::Infeasible;
        return {};
    }

    const auto successors = memory_detail::fork_states( state, cases, states );

    MemoryOutcomes< T > outcomes;
    for ( u64 i = 0; i < cases.size(); ++i )
        outcomes.push_back( memory_detail::install_outcome( *successors[ i ], cases[ i ], step ) );

    return outcomes;
}

} // namespace sala::sym::exec
