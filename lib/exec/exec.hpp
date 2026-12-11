#pragma once

#include "analysis/analysis.hpp"
#include "core/config.hpp"
#include "core/program.hpp"
#include "core/types.hpp"
#include "exec/eval/eval.hpp"
#include "exec/branch/fold_analysis.hpp"
#include "exec/branch/enum_fold.hpp"
#include "exec/branch/bool_tail.hpp"
#include "exec/branch/pure_return.hpp"
#include "exec/mem/memory.hpp"
#include "exec/query/queries.hpp"
#include "exec/state.hpp"
#include "expr/context.hpp"
#include "output/session.hpp"
#include "search/search.hpp"
#include "smt/context.hpp"
#include "smt/error.hpp"
#include "trace/recorder.hpp"

#include <array>


namespace sala::sym::exec
{

using RunResult = AnalysisResult;


RunResult result( const StateManager &states );

struct Executor
{
    Executor( Program program, const ExecConfig &config,
        StateManager::ReleaseObserver before_release = {} );

    Executor( const Executor & ) = delete;
    Executor &operator=( const Executor & ) = delete;
    Executor( Executor && ) = delete;
    Executor &operator=( Executor && ) = delete;

    RunResult run();

    static bool confirms( Program, ExecConfig, const ConcreteTestCase & );

    const char *trace_error() const noexcept
    {
        return _trace ? _trace->error() : nullptr;
    }

    const Analysis &analysis() const
    {
        return _analysis;
    }

    const output::Session *output() const
    {
        return _output.get();
    }

    const Statistics &statistics() const
    {
        return _stats;
    }

    u64 num_states() const { return _states.states().size(); }
    const State &state( u64 index ) const { return *_states.states().at( index ); }

private:

    const ConcreteTestCase *_forced = nullptr;
    Program _program;
    const ExecConfig &_config;

    Statistics _stats;
    Analysis _analysis;
    ptr< output::Session > _output;
    ptr< trace::Recorder > _trace;

    smt::Context _smt;
    Expr::Context &_ctx;

    exec::StateManager _states;
    Queries _queries;

    MemoryAccess _memory;
    ptr< Searcher > _search;

    eval::Evaluator _eval;


    void init();
    void reset();

    void init_program();
    void init_program( State & );
    std::vector< Expr > init_entry( State &, mem::ScopeId scope );

    void enter_entry( State & );
    void enter( State &, u32 function, view< Expr > args, mem::ScopeId scope );

    template< typename T >
    T setup_result( MemoryOutcomes< T > );

    Expr allocate( State &, const mem::AllocRequest & );
    void store( State &, const Expr &, u64 bytes, const Expr & );
    Expr allocate_stack( State &, u64 bytes, mem::ScopeId scope );
    Expr extent( u64 bytes ) const;

    void execute();

    void record_pending();
    void update_search( const State &, view< State * > successors );

    void fail( State &, Terminal::Error, Expr guard );

    template< typename Action >
    void attempt( State &, Action && );

    void handle_result( State &state, eval::Result &&result );
    void handle( State &, eval::GuardedError && );
    void handle( State &, eval::Advance && );
    void handle( State &, eval::Return && );
    void handle( State &, eval::Halt && );
    void handle( State &, eval::Jump && );
    void handle( State &, eval::Branch && );
    void handle( State &, eval::Call && );
    void handle( State &, eval::FloatToInt && );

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

    BranchFoldAnalysis _branch_folds{ _program };
    EnumFoldAnalysis _enum_folds{ _program };
    BoolTailAnalysis _bool_tails{ _program };
    PureReturnAnalysis _pure_returns{ _program };

    bool fold_enumeration( State &, const eval::Branch & );
    bool fold_bool_tail( State &, const eval::Branch & );
    bool fold_pure_return( State &, const eval::Branch & );
    opt< Expr > fold_value( const State &, const Instr &,
        view< Temporary > temporaries, std::vector< FoldInput > &inputs );
    bool fold_branch( State &, const eval::Branch & );
    bool fold_diamond( State &, const eval::Branch & );
    bool commit_fold( State &, mem::State memory, u64 cost, u32 join );

    void external_call( State &, eval::Call & );
    void external_pointer_result( MemoryOutcomes< Expr >, const Expr &destination );
    void external_start( State &, ExternalOperation );
    void external_step( State & );

    void output_step( State & );
    void output_string( State & );
    void output_conversion( State &, const Expr & );
    void output_argument_conversion( State &, const Expr & );
    void output_integer_argument( State & );
    void output_string_argument( State & );
    void output_count( State &, const Expr & );
    void output_finish( State & );

    void compare_step( State & );
    void compare_check( State & );
    void compare_read( State & );
    void compare_finish( State & );

    void string_step( State & );
    void substring_step( State & );
    void substring_needle( State &, const Expr &needle );
    void substring_match( State &, const Expr &needle, const Expr &byte );
    void substring_mismatch( State &, const Expr &byte );

    void copy_step( State & );
    void copy_read( State & );
    void copy_source_byte( State &, const Expr & );
    void copy_source_done( State &, u64 bytes );
    void copy_prepare( State & );
    void copy_overlap( State & );
    void copy_write( State & );
    void copy_emit( State & );
    void copy_store( State &, const Expr & );

    void scan_next( State &, bool matched = false );
    void scan_finish( State &, u64 bytes, const Expr & );

    template< typename False, typename True >
    void scan_branch( State &, const Expr &, False &&, True && );

    template< typename Action >
    void scan_load( State &, const Expr &, u64 offset, Action && );

    void input( State &, eval::Call &, InputType );
    void generate_test( const State & );

    void jump( State &, u32 block );
};

template< typename Action >
void Executor::attempt( State &state, Action &&action )
{
    try
    {
        action();
    }
    catch ( const exc::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.bool_val( true ) );
    }
    catch ( const smt::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.bool_val( true ) );
    }
    catch ( const smt::BackendFailure &error )
    {
        fail( state, mem::SolverFailure( error.what() ), _ctx.bool_val( true ) );
    }
}

} // namespace sala::sym
