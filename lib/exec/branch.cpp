#include "exec/branch.hpp"

#include "expr/context.hpp"

#include <array>


namespace sala::sym::exec
{
namespace
{

struct Case
{
    Expr guard;
    u32 block;
    bool feasible = false;
    opt< mem::Incomplete > failure;
};

using Cases = std::array< Case, 2 >;

void check_branch( const State &state,
    const instr::Branch &branch, const Expr::Context &ctx )
{
    ASSERT( state.status == State::Status::Running,
        "cannot branch a terminal state" );
    ASSERT( branch.condition.valid() && branch.condition.is_bool(),
        "branch condition must be a Boolean expression" );
    ASSERT( &branch.condition.ctx() == &ctx,
        "branch condition belongs to a different context" );
}

std::vector< BranchArm > literal_branch( State &state,
    const instr::Branch &branch, const Expr &condition )
{
    const auto block = condition.is_true() ? branch.true_block : branch.false_block;
    return { BranchArm{ &state, block, condition.ctx().bool_val( true ), {} } };
}

void check_feasibility( Cases &cases, const PathCond &path, Queries &queries )
{
    for ( auto &arm : cases )
    {
        if ( arm.guard.is_false() )
            continue;

        const auto query = queries.may_be_true( arm.guard, path.constraints() );

        if ( const auto *failure = std::get_if< QueryFailure >( &query ) )
            arm.failure = to_incomplete( *failure );
        else if ( const auto *feasible = std::get_if< bool >( &query ) )
            arm.feasible = *feasible;
    }
}

const Case *select_original( const Cases &cases )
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

std::vector< BranchArm > fork_states( State &state, Cases &cases,
    const Case &original, StateManager &states )
{
    std::vector< BranchArm > arms;
    for ( auto &arm : cases )
    {
        if ( !arm.feasible && !arm.failure )
            continue;

        auto &successor = &arm == &original ? state : states.fork( state );
        arms.push_back( BranchArm{ &successor, arm.block, arm.guard,
            std::move( arm.failure ) } );
    }

    return arms;
}

void constrain_paths( std::vector< BranchArm > &arms )
{
    for ( auto &arm : arms )
    {
        if ( !arm.failure )
            arm.state->path_cond.add( arm.guard );
    }
}

} // namespace

std::vector< BranchArm > fork_branch( State &state, const instr::Branch &branch,
    StateManager &states, Queries &queries )
{
    auto &ctx = queries.expr_ctx();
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

    check_feasibility( cases, state.path_cond, queries );
    const auto *original = select_original( cases );
    if ( !original )
    {
        state.status = State::Status::Infeasible;
        return {};
    }

    auto arms = fork_states( state, cases, *original, states );
    constrain_paths( arms );

    return arms;
}

} // namespace sala::sym::exec
