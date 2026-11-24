#pragma once

#include "expr/context.hpp"


namespace sala::sym::mem
{

struct StorageByte
{
    Expr value;
    Expr initialized;
};

struct ArrayStorage
{
    ArrayStorage( Expr::Context &ctx, u32 ptr_bits )
        : _bytes( make_array( ctx, ptr_bits, ctx.bv_val( 0, 8 ) ) )
        , _initialized( make_array( ctx, ptr_bits, ctx.bool_val( false ) ) )
    {}

    StorageByte read( const Expr &index ) const
    {
        auto &ctx = _bytes.ctx();

        return
        {
            ctx.array_select( _bytes, index ).simplify(),
            ctx.array_select( _initialized, index ).simplify()
        };
    }

    void write( const Expr &index, const StorageByte &byte )
    {
        auto &ctx = _bytes.ctx();

        ASSERT( byte.value.valid() && byte.value.is_bv() && byte.value.width() == 8 );
        ASSERT( byte.initialized.valid() && byte.initialized.is_bool() );

        auto bytes = ctx.array_store( _bytes, index, byte.value );
        auto initialized = ctx.array_store( _initialized, index, byte.initialized );

        _bytes = std::move( bytes );
        _initialized = std::move( initialized );
    }

    void copy( u64 destination, u64 source, u64 length )
    {
        auto &ctx = _bytes.ctx();

        const auto snapshot = *this;
        auto next = *this;
        const auto bits = _bytes.sort().index_width();

        for ( u64 i = 0; i < length; ++i )
        {
            next.write( ctx.bv_val( destination + i, bits ),
                snapshot.read( ctx.bv_val( source + i, bits ) ) );
        }

        *this = std::move( next );
    }

private:

    Expr _bytes;
    Expr _initialized;

    Expr make_array( Expr::Context &ctx, u32 ptr_bits, Expr value )
    {
        return ctx.const_array( ctx.bv_sort( ptr_bits ), std::move( value ) );
    }
};

} // namespace sala::sym::mem
