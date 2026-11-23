#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > fill( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &dst, const Expr &value, const Expr &extent )
{
    using Step = Memory::Step< Unit >;
    using ERR = ErrorResultStep< Step >;

    check_expr( ctx, value );
    auto guard = ctx.bool_val( true );
    if ( !value.is_bv() || value.width() != 8 )
        return ERR::Incomplete( guard, "fill value must be an 8-bit bitvector" );

    auto &data = memory_data( state );
    const auto checked = check_write_range( ctx, layout, data, dst, extent );

    if ( const auto *fault = std::get_if< mem::Fault >( &checked ) )
        return ERR::Failure( guard, *fault );

    if ( const auto *error = std::get_if< mem::Incomplete >( &checked ) )
        return ERR::Failure( guard, *error );

    const auto range = std::get< WriteRange >( checked );
    if ( range.bytes == 0 )
        return Step::success( guard, std::move( state ), Unit{} );

    const auto byte = value.simplify();
    const auto native = byte.numeral_u64();
    for ( u64 i = 0; i < range.bytes; ++i )
    {
        if ( native )
            data.storage.write( range.address + i ) = static_cast< u8 >( *native );
        else
            data.storage.write( range.address + i ) = byte;
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
