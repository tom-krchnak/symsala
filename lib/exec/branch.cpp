#include "exec/branch.hpp"

#include "expr/context.hpp"


namespace sala::sym::exec
{

BranchTransitions::BranchTransitions( StateManager &states, Queries &queries )
    : _states( states )
    , _queries( queries )
{}

void BranchTransitions::check_branch( const State &state,
    const eval::Branch &branch, const Expr::Context &ctx )
{
    ASSERT( state.status == State::Status::Running,
        "cannot branch a terminal state" );
    ASSERT( branch.condition.valid() && branch.condition.is_bool(),
        "branch condition must be a Boolean expression" );
    ASSERT( &branch.condition.ctx() == &ctx,
        "branch condition belongs to a different context" );
}

BranchOutcomes BranchTransitions::literal_branch( State &state,
    const eval::Branch &branch, const Expr &condition )
{
    const auto true_value = condition.ctx().bool_val( true );
    const auto block = condition.is_true()
        ? branch.true_block
        : branch.false_block;

    return { BranchOutcome{ &state, block, true_value, {} } };
}

void BranchTransitions::check_feasibility( Cases &cases, const PathCond &path )
{
    for ( auto &arm : cases )
    {
        if ( arm.guard.is_false() )
            continue;

        const auto query = _queries.may_be_true( arm.guard, path.constraints() );

        if ( const auto *failure = std::get_if< QueryFailure >( &query ) )
            arm.failure = to_incomplete( *failure );
        else if ( const auto *feasible = std::get_if< bool >( &query ) )
            arm.feasible = *feasible;
    }
}

const BranchTransitions::Case *
BranchTransitions::select_original( const Cases &cases )
{
    if ( cases[ 0 ].feasible )
        return &cases[ 0 ];
    if ( cases[ 1 ].feasible )
        return &cases[ 1 ];
    if ( cases[ 0 ].failure )
        return &cases[ 0 ];
    if ( cases[ 1 ].failure )
        return &cases[ 1 ];

    return nullptr;
}

BranchOutcomes BranchTransitions::fork_states( State &state, Cases &cases,
    const Case &original )
{
    BranchOutcomes arms;
    for ( auto &arm : cases )
    {
        if ( !arm.feasible && !arm.failure )
            continue;

        auto &successor = &arm == &original ? state : _states.fork( state );
        arms.push_back( BranchOutcome{ &successor, arm.block, arm.guard,
            std::move( arm.failure ) } );
    }

    return arms;
}

void BranchTransitions::constrain_paths( BranchOutcomes &arms )
{
    for ( auto &arm : arms )
    {
        if ( !arm.failure )
            arm.state->path_cond.add( arm.guard );
    }
}

BranchOutcomes BranchTransitions::apply(
    State &state, const eval::Branch &branch )
{
    auto &ctx = _queries.expr_ctx();
    check_branch( state, branch, ctx );

    const auto condition = branch.condition.simplify();
    if ( condition.is_true() || condition.is_false() )
        return literal_branch( state, branch, condition );

    const auto negation = ctx.make( Expr::Op::Not, condition ).simplify();
    Cases cases
    {
        Case{ negation, branch.false_block },
        Case{ condition, branch.true_block }
    };

    check_feasibility( cases, state.path_cond );
    const auto *original = select_original( cases );
    if ( !original )
    {
        state.status = State::Status::Infeasible;
        return {};
    }

    auto arms = fork_states( state, cases, *original );
    constrain_paths( arms );

    return arms;
}

} // namespace sala::sym::exec
