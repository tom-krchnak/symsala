#include "exec/branch/transitions.hpp"

#include "expr/context.hpp"


namespace sala::sym::exec
{

BranchTransitions::BranchTransitions( StateManager &states,
        Queries &queries, bool infer_complement )
    : _states( states )
    , _queries( queries )
    , _infer_complement( infer_complement )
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

void BranchTransitions::check_feasibility( Cases &cases, const PathCond &path )
{
    if ( path.known_feasible() )
    {
        if ( const auto known = path.known_truth( cases[ 0 ].guard ) )
        {
            cases[ 0 ].feasible = *known;
            cases[ 1 ].feasible = !*known;
            return;
        }
    }

    bool reuse_prefix = false;
    for ( auto &arm : cases )
    {
        if ( arm.guard.is_false() )
            continue;

        const auto query = _infer_complement
            ? _queries.check_branch_arm( arm.guard, path, reuse_prefix )
            : _queries.may_be_true_on_path( arm.guard, path );
        reuse_prefix = query.has_value();

        if ( query.is_failure() )
            arm.failure = to_incomplete( query.failure() );
        else if ( query.has_value() )
        {
            arm.feasible = query.value();
            const bool infer_complement = _infer_complement
                && &arm == &cases[ 0 ] && !arm.feasible && path.known_feasible();

            if ( infer_complement )
            {
                cases[ 1 ].feasible = true;
                return;
            }
        }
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
            arm.state->path_cond.add_feasible( arm.guard );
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

    const auto negation = ( !condition ).simplify();
    Cases cases
    {
        Case{ negation, branch.false_block },
        Case{ condition, branch.true_block }
    };

    check_feasibility( cases, state.path_cond );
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
