#pragma once

#include "exec/attempt.hpp"
#include "exec/external/call.hpp"
#include "exec/mem/memory.hpp"
#include "expr/context.hpp"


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
    attempt_execution( _ctx, std::forward< Action >( action ),
        [ & ]( eval::GuardedError error )
    {
        fail( state, std::move( error.error ), std::move( error.guard ) );
    } );
}

} // namespace sala::sym::exec::external
