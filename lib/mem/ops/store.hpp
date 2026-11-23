#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"

namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > store( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer, const Expr &value, const StoreSpec &spec )
{
    using Step = Memory::Step< Unit >;
    using ERR = ErrorResult;

    check_expr( ctx, pointer );
    check_expr( ctx, value );
    check_expr( ctx, spec.enable );

    ASSERT( spec.enable.is_bool(), "store enable must be boolean" );

    const auto enable = spec.enable.simplify();
    if ( enable.is_false() )
        return Step::success( ctx.bool_val( true ), std::move( state ), Unit{} );

    const bool widths_match = value.is_bv() && ( spec.access.value_bits == 0
        || value.width() == spec.access.value_bits );
    if ( !widths_match )
    {
        auto error = ERR::Incomplete( "stored value width does not match the access" );
        return disabled_or_failure< Unit >( std::move( state ), enable, error, Unit{} );
    }

    const auto checked = check_access( memory_data( std::as_const( state ) ),
        layout, pointer, spec.access, AccessKind::Write );

    if ( const auto *fault = std::get_if< Fault >( &checked ) )
        return disabled_or_failure< Unit >( std::move( state ), enable, *fault, Unit{} );

    if ( const auto *incomplete = std::get_if< mem::Incomplete >( &checked ) )
        return disabled_or_failure< Unit >( std::move( state ), enable, *incomplete, Unit{} );

    const auto address = std::get< u64 >( checked );

    Memory::State disabled;
    if ( !enable.is_true() )
        disabled = state;

    auto &data = memory_data( state );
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

    auto step = Step::success( enable, std::move( state ), Unit{} );
    if ( !enable.is_true() )
    {
        step.add_success( ctx.make( Expr::Op::Not, enable ).simplify(),
            std::move( disabled ), Unit{} );
    }

    return step;
}

} // namespace sala::sym::mem::ops
