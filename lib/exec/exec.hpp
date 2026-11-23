#pragma once

#include "core/config.hpp"
#include "core/program.hpp"
#include "core/types.hpp"
#include "exec/instr/eval.hpp"
#include "exec/memory.hpp"
#include "exec/queries.hpp"
#include "exec/state.hpp"
#include "expr/context.hpp"
#include "search/search.hpp"
#include "smt/context.hpp"


namespace sala::sym::exec
{

enum class RunResult
{
    Exhausted,
    Covered,
    Incomplete
};


RunResult result( const StateManager &states );

struct Executor
{
    Executor( const Program &program, const ExecConfig &config );

    RunResult run();

    u64 num_states() const { return _states.states().size(); }
    const State &state( u64 index ) const { return *_states.states().at( index ); }

private:

    ProgramView _program;
    const ExecConfig &_config;

    smt::Context _smt;
    Expr::Context &_ctx;
    Queries _queries;

    MemoryAccess _memory;

    exec::StateManager _states;
    ptr< Searcher > _search;

    instr::Evaluator _eval;


    void init();
    void reset();

    void init_program();
    void init_program( State & );
    std::vector< Expr > init_entry( State &, mem::ScopeId scope );

    void enter_entry( State & );
    void enter( State &, u32 function, view< Expr > args, mem::ScopeId scope );

    Expr allocate_stack( State &, u64 bytes, mem::ScopeId scope );
    Expr extent( u64 bytes ) const;

    void execute();

    void fail( State &, Terminal::Error, Expr guard );

    template< typename Action >
    void attempt( State &, Action && );

    void handle_result( State &state, instr::Result &&result );
    void handle( State &, instr::Advance && );
    void handle( State &, instr::Return && );
    void handle( State &, instr::Halt && );
    void handle( State &, instr::Jump && );
    void handle( State &, instr::Branch && );
    void handle( State &, instr::Call && );

    void jump( State &, u32 block );
};

} // namespace sala::sym
