#pragma once

#include "core/error.hpp"
#include "exec/eval/outcome.hpp"
#include "expr/context.hpp"
#include "mem/error.hpp"
#include "smt/error.hpp"

#include <utility>


namespace sala::sym::exec
{

template< typename Action, typename ErrorSink >
void attempt_execution( Expr::Context &ctx, Action &&action, ErrorSink &&on_error )
{
    const auto emit = [ & ]( mem::Incomplete error )
    {
        std::forward< ErrorSink >( on_error )(
            eval::GuardedError{ std::move( error ), ctx.TRUE } );
    };

    try
    {
        std::forward< Action >( action )();
    }
    catch ( const exc::Unsupported &error )
    {
        emit( mem::Unsupported( error.what() ) );
    }
    catch ( const smt::Unsupported &error )
    {
        emit( mem::Unsupported( error.what() ) );
    }
    catch ( const smt::BackendFailure &error )
    {
        emit( mem::SolverFailure( error.what() ) );
    }
}

} // namespace sala::sym::exec
