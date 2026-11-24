#include "exec/mem/transition.hpp"

#include "exec/queries.hpp"
#include "expr/context.hpp"


namespace sala::sym::exec
{

MemoryTransitions::MemoryTransitions( StateManager &states, Queries &queries )
    : _states( states )
    , _queries( queries )
{}

void MemoryTransitions::check_cases( const State &state, const Cases &cases,
    Expr::Context &ctx )
{
    ASSERT( state.status == State::Status::Running,
        "cannot consume memory for a terminal state" );

    for ( const auto &arm : cases )
    {
        ASSERT( arm.guard.valid() && arm.guard.is_bool() && &arm.guard.ctx() == &ctx,
            "invalid memory outcome guard" );
    }
}

void MemoryTransitions::add_uncovered( Cases &cases, Expr::Context &ctx )
{
    auto covered = ctx.bool_val( false );
    for ( const auto &arm : cases )
        covered = ctx.make( Expr::Op::Or, covered, arm.guard ).simplify();

    auto uncovered = ctx.make( Expr::Op::Not, covered ).simplify();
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

        if ( !arm.guard.is_true() || !path.constraints().empty() )
        {
            const auto query = _queries.may_be_true( arm.guard, path.constraints() );

            if ( const auto *failure = std::get_if< QueryFailure >( &query ) )
                arm.error = to_incomplete( *failure );
            else
            {
                const auto *feasible = std::get_if< bool >( &query );
                if ( !feasible || !*feasible )
                    continue;
            }
        }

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
