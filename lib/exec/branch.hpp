#pragma once

#include "exec/eval/outcome.hpp"
#include "exec/query/queries.hpp"
#include "exec/state.hpp"

#include <array>
#include <vector>


namespace sala::sym::exec
{

struct BranchOutcome
{
    State *state;
    u32 block;
    Expr guard;
    opt< mem::Incomplete > failure;
};

using BranchOutcomes = std::vector< BranchOutcome >;

struct BranchTransitions
{
    BranchTransitions( StateManager &, Queries &, bool infer_complement = false );

    BranchOutcomes apply( State &, const eval::Branch & );

private:

    struct Case
    {
        Expr guard;
        u32 block;
        bool feasible = false;
        opt< mem::Incomplete > failure;
    };

    using Cases = std::array< Case, 2 >;

    StateManager &_states;
    Queries &_queries;


    static void check_branch( const State &,
        const eval::Branch &, const Expr::Context & );
    static BranchOutcomes literal_branch( State &,
        const eval::Branch &, const Expr & );
    static const Case *select_original( const Cases & );
    static void constrain_paths( BranchOutcomes & );

    bool _infer_complement;
    void check_feasibility( Cases &, const PathCond & );
    BranchOutcomes fork_states( State &, Cases &, const Case &original );
};

} // namespace sala::sym::exec
