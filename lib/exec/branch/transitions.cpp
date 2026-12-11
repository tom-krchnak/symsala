#include "exec/branch/transitions.hpp"

#include "expr/context.hpp"


namespace sala::sym::exec
{

BranchTransitions::BranchTransitions( StateManager &states,
        Queries &queries )
    : _states( states )
    , _queries( queries )
{}

void BranchTransitions::check_branch( const State &state,
    const eval::Branch &branch, const Expr::Context &ctx )
{
    ASSERT( state.status() == State::Status::Running,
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
        if ( arm.failure )
            continue;

        auto &path = arm.state->path_cond;
        if ( arms.size() == 1 && path.known_feasible() )
            path.remember_entailed( arm.guard );
        else
            path.add_feasible( arm.guard );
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

    const auto checked = _queries.check_branch( condition, state.path_cond );
    Cases cases
    {
        Case{ checked[ 0 ].guard, branch.false_block },
        Case{ checked[ 1 ].guard, branch.true_block }
    };

    for ( u32 i = 0; i < checked.size(); ++i )
    {
        const auto &query = checked[ i ].result;
        if ( query.is_failure() )
            cases[ i ].failure = to_incomplete( query.failure() );
        else if ( query.has_value() )
            cases[ i ].feasible = query.value();
    }

    const auto *original = select_original( cases );
    if ( !original )
    {
        _states.set_status( state, State::Status::Infeasible );
        return {};
    }

    auto arms = fork_states( state, cases, *original );
    constrain_paths( arms );

    return arms;
}

} // namespace sala::sym::exec
