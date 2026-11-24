#pragma once

#include "core/error.hpp"
#include "exec/state.hpp"

namespace sala::sym::exec
{

struct MemoryFailure : exc::Error
{
    template< typename Error >
    MemoryFailure( Expr guard, Error error )
        : exc::Error( exc::loc::current(), error.reason )
        , guard( std::move( guard ) )
        , error( std::move( error ) )
    {}

    Expr guard;
    std::variant< mem::Fault, mem::Incomplete > error;
};

struct MemoryAccess
{
    MemoryAccess( const Program &program, const ExecConfig &config,
        Expr::Context &context );

    mem::State initial() const { return _memory->initial(); }
    mem::State fork( const mem::State &state ) const { return _memory->fork( state ); }

    Expr allocate( State &, const mem::AllocRequest & );
    void deallocate( State &, const Expr &address );
    Expr reallocate( State &, const Expr &address, const Expr &extent );

    void retire_scope( State &, mem::ScopeId );
    void retire_frame( State & );

    Expr load( State &, const Expr &address, u64 bytes );
    void store( State &, const Expr &address, u64 bytes, const Expr &value );

    void copy( State &, const Expr &dst, const Expr &src,
        const Expr &extent, mem::OverlapPolicy );

    void fill( State &, const Expr &dst, const Expr &value, const Expr &extent );
    void symbolize( State &, const Expr &dst, const Expr &extent );

    Expr::Context &ctx() const { return _memory->expr_ctx(); }
    TargetLayout layout() const { return _memory->layout(); }

private:

    ptr< mem::Memory > _memory;
};

} // namespace sala::sym::exec
