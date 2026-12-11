#pragma once

#include "exec/external/call.hpp"
#include "exec/mem/memory.hpp"
#include "expr/context.hpp"
#include "smt/error.hpp"


namespace sala::sym::exec::external
{

struct CallEvaluator
{
    CallEvaluator( MemoryAccess &memory, InputPolicy inputs )
        : _memory( memory )
        , _ctx( memory.ctx() )
        , _inputs( inputs )
    {}

    CallOutcomes evaluate( State &, const sala::Function &, eval::Call & );

private:

    MemoryAccess &_memory;
    Expr::Context &_ctx;
    InputPolicy _inputs;
    CallOutcomes _outcomes;

    void dispatch( State &, const sala::Function &, eval::Call & );
    void input( State &, const sala::Function &, eval::Call &, InputType );
    void pointer_result( MemoryOutcomes< Expr >, const Expr &destination );
    void finish( MemoryOutcomes< Unit > );
    void fail( State &, Terminal::Error, Expr guard );

    template< typename Action >
    void attempt( State &, Action && );
};

template< typename Action >
void CallEvaluator::attempt( State &state, Action &&action )
{
    try
    {
        action();
    }
    catch ( const exc::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.TRUE );
    }
    catch ( const smt::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.TRUE );
    }
    catch ( const smt::BackendFailure &error )
    {
        fail( state, mem::SolverFailure( error.what() ), _ctx.TRUE );
    }
}

} // namespace sala::sym::exec::external
