#include "exec/mem/transition.hpp"

#include "exec/query/queries.hpp"
#include "expr/context.hpp"


namespace sala::sym::exec
{

MemoryTransitions::MemoryTransitions( StateManager &states, Queries &queries )
    : _states( states )
    , _queries( queries )
{}

bool MemoryTransitions::certified_unconditional( const State &state,
    const Expr &guard ) const
{
    const auto ctx = state.path_cond._context;

    return state.status() == State::Status::Running
        && state.path_cond.known_feasible() && guard.valid() && guard.is_bool()
        && &guard.ctx() == &_queries.expr_ctx()
        && ( !ctx || ctx == &guard.ctx() ) && guard.is_true();
}

void MemoryTransitions::check_cases( const State &state, const Cases &cases,
    Expr::Context &ctx )
{
    ASSERT( state.status() == State::Status::Running,
        "cannot consume memory for a terminal state" );

    for ( const auto &arm : cases )
    {
        ASSERT( arm.guard.valid() && arm.guard.is_bool() && &arm.guard.ctx() == &ctx,
            "invalid memory outcome guard" );
    }
}

void MemoryTransitions::add_uncovered( Cases &cases, Expr::Context &ctx )
{
    for ( const auto &arm : cases )
    {
        if ( arm.guard.is_true() )
            return;
    }

    auto covered = ctx.bool_val( false );
    for ( const auto &arm : cases )
        covered = ( covered || arm.guard ).simplify();

    auto uncovered = ( !covered ).simplify();
    if ( uncovered.is_false() )
        return;

    cases.push_back( Case{ std::move( uncovered ), 0,
        mem::SolverFailure( "memory outcomes did not cover the current path" ) } );
}

MemoryTransitions::Cases MemoryTransitions::check_feasibility( Cases cases,
    const PathCond &path )
{
    Cases selected;
    for ( auto &arm : cases )
    {
        if ( arm.guard.is_false() )
            continue;

        const auto query = _queries.may_be_true_on_path( arm.guard, path );

        if ( query.is_failure() )
            arm.error = to_incomplete( query.failure() );
        else if ( !query.has_value() || !query.value() )
            continue;

        selected.push_back( std::move( arm ) );
    }

    return selected;
}

const MemoryTransitions::Case &MemoryTransitions::select_original( const Cases &cases )
{
    for ( const auto &arm : cases )
    {
        if ( !arm.error )
            return arm;
    }

    return cases.front();
}

MemoryTransitions::Cases MemoryTransitions::select_cases( const State &state, Cases cases )
{
    auto &ctx = _queries.expr_ctx();
    check_cases( state, cases, ctx );

    add_uncovered( cases, ctx );

    return check_feasibility( std::move( cases ), state.path_cond );
}

std::vector< State * > MemoryTransitions::fork_states( State &state, const Cases &cases )
{
    ASSERT( !cases.empty(), "cannot fork an empty selection" );

    const auto &original = select_original( cases );
    std::vector< State * > successors;

    for ( const auto &arm : cases )
    {
        if ( &arm == &original )
            successors.push_back( &state );
        else
            successors.push_back( &_states.fork( state ) );
    }

    return successors;
}

} // namespace sala::sym::exec
