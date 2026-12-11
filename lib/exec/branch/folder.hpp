#pragma once

#include "exec/branch/fold_analysis.hpp"
#include "exec/branch/enum_fold.hpp"
#include "exec/branch/bool_tail.hpp"
#include "exec/branch/pure_return.hpp"
#include "exec/eval/outcome.hpp"
#include "exec/mem/memory.hpp"


namespace sala::sym::exec
{

struct PreparedFold
{
    mem::State memory;
    u64 cost;
    u32 join;
};

struct BranchFolder
{

    BranchFolder( const Program &program, MemoryAccess &memory )
        : _program( program )
        , _memory( memory )
        , _ctx( memory.ctx() )
    {}

    opt< PreparedFold > prepare_enumeration( const State &, const eval::Branch & );
    opt< PreparedFold > prepare_bool_tail( const State &, const eval::Branch & );
    opt< PreparedFold > prepare_pure_return( const State &, const eval::Branch & );
    opt< PreparedFold > prepare_diamond( const State &, const eval::Branch & );

private:

    struct FoldInput
    {
        Descriptor descriptor;
        u32 index;
        Expr value;
    };

    struct Temporary
    {
        u32 local;
        Expr value;
    };

    const Program &_program;
    MemoryAccess &_memory;
    Expr::Context &_ctx;

    BranchFoldAnalysis _branch_folds{ _program };
    EnumFoldAnalysis _enum_folds{ _program };
    BoolTailAnalysis _bool_tails{ _program };
    PureReturnAnalysis _pure_returns{ _program };

    opt< Expr > fold_value( const State &, const Instr &,
        view< Temporary > temporaries, std::vector< FoldInput > &inputs );
};

} // namespace sala::sym::exec
