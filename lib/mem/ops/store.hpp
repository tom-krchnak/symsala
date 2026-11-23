#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"

namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > store( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer, const Expr &value, const StoreSpec &spec )
{
    using Step = Memory::Step< Unit >;
    using ERR = ErrorResultStep< Step >;

    check_expr( ctx, pointer );
    check_expr( ctx, value );
    check_expr( ctx, spec.enable );
    auto guard = ctx.bool_val( true );
    if ( spec.enable.is_false() )
        return Step::success( guard, std::move( state ), Unit{} );

    if ( !spec.enable.is_true() )
        return ERR::Incomplete( guard, "symbolically enabled stores are not supported" );

    const bool widths_match = value.is_bv() && ( spec.access.value_bits == 0
        || value.width() == spec.access.value_bits );
    if ( !widths_match )
        return ERR::Incomplete( guard, "stored value width does not match the access" );

    auto &data = memory_data( state );
    const auto checked = check_access( data, layout, pointer, spec.access, AccessKind::Write );
    if ( const auto *fault = std::get_if< Fault >( &checked ) )
        return ERR::Failure( guard, *fault );

    if ( const auto *incomplete = std::get_if< mem::Incomplete >( &checked ) )
        return ERR::Failure( guard, *incomplete );

    const auto address = std::get< u64 >( checked );

    const auto stored = spec.access.sub_byte == SubBytePolicy::LowBit
        ? ctx.make( Expr::Op::ZExt, value, 7 ) : value;

    for ( u64 i = 0; i < spec.access.byte_extent; ++i )
    {
        auto byte = ctx.make( Expr::Op::Extract, stored, i * 8 + 7, i * 8 ).simplify();
        const auto native = byte.numeral_u64();
        if ( native )
            data.storage.write( address + i ) = static_cast< u8 >( *native );
        else
            data.storage.write( address + i ) = std::move( byte );
    }

    return Step::success( guard, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
