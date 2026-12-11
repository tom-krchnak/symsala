#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > fill( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &dst, const Expr &value, const Expr &extent )
{
    using Step = Memory::Step< Unit >;
    check_expr( ctx, value );
    auto guard = ctx.bool_val( true );
    if ( !value.is_bv() || value.width() != 8 )
        return Step::incomplete( guard, "fill value must be an 8-bit bitvector" );

    check_expr( ctx, dst );
    check_expr( ctx, extent );

    const auto &view = memory_data( std::as_const( state ) );

    const auto address = concrete( dst );
    const auto length = concrete( extent );

    const auto write_bytes = [ & ]( ByteStorage &storage, u64 base, u64 bytes )
    {
        const auto byte = value.simplify();
        const auto native = byte.numeral_u64();

        for ( u64 i = 0; i < bytes; ++i )
        {
            if ( native )
                storage.write( base + i, static_cast< u8 >( *native ) );
            else
                storage.write( base + i, byte );
        }
    };

    if ( !address || !length || view.allocator.is_symbolic() )
    {
        const auto checked = check_bulk_range( ctx, layout, view,
            dst, extent, AccessKind::Write );

        if ( !checked.has_value() )
            return Step::failure( guard, checked.error() );

        return update_bulk( std::move( state ), checked.value(), extent,
            [ & ]( ByteStorage &storage )
            {
                const bool use_concrete = !storage.is_array()
                    && address && length && *length
                    && *length <= ByteStorage::max_concrete_bytes
                    && *length - 1 <= layout.max() - *address;

                if ( use_concrete )
                    write_bytes( storage, *address, *length );
                else
                {
                    storage.promote();
                    storage.array().fill( dst, extent, { value, ctx.TRUE } );
                }
            } );
    }

    auto &data = memory_data( state );
    const auto checked = check_write_range( ctx, layout, data, dst, extent );

    if ( !checked.has_value() )
        return Step::failure( guard, checked.error() );

    const auto range = checked.value();
    if ( range.bytes == 0 )
        return Step::success( guard, std::move( state ), Unit{} );

    if ( range.bytes <= ByteStorage::max_concrete_bytes && !data.storage.is_array() )
        write_bytes( data.storage, range.address, range.bytes );
    else
    {
        data.storage.promote();
        data.storage.array().fill( dst, extent, { value, ctx.TRUE } );
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
