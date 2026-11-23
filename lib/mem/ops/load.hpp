#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Expr > load( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer, const Memory::LoadSpec &spec )
{
    using Step = Memory::Step< Expr >;
    using ERR = ErrorResultStep< Step >;

    check_expr( ctx, pointer );
    check_expr( ctx, spec.enable );

    auto guard = ctx.bool_val( true );
    if ( spec.enable.is_false() && spec.fallback )
    {
        check_expr( ctx, *spec.fallback );
        ASSERT( spec.fallback->is_bv() && spec.fallback->width() == spec.access.value_bits );
        return Step::success( guard, std::move( state ), *spec.fallback );
    }

    if ( !spec.enable.is_true() )
    {
        return ERR::Incomplete( guard,
            "conditional loads require a literal enable and disabled loads need a fallback" );
    }

    const auto &data = memory_data( state );
    const auto checked = check_access( data, layout, pointer, spec.access, AccessKind::Read );

    if ( const auto *fault = std::get_if< Fault >( &checked ) )
        return ERR::Failure( guard, *fault );

    if ( const auto *incomplete = std::get_if< mem::Incomplete >( &checked ) )
        return ERR::Failure( guard, *incomplete );

    const auto address = std::get< u64 >( checked );

    Expr value;
    for ( u64 i = spec.access.byte_extent; i > 0; --i )
    {
        const auto &cell = data.storage.read( address + i - 1 );
        if ( std::holds_alternative< std::monostate >( cell ) )
            return ERR::Uninitialized( guard, "read of an uninitialized byte" );

        const auto *native = std::get_if< u8 >( &cell );
        Expr byte = native ? ctx.bv_val( *native, 8 ) : std::get< Expr >( cell );
        value = value.valid() ? ctx.make( Expr::Op::Concat, value, byte ) : std::move( byte );
    }

    if ( spec.access.sub_byte == SubBytePolicy::LowBit )
        value = ctx.make( Expr::Op::Extract, value, 0, 0 );

    return Step::success( guard, std::move( state ), value.simplify() );
}

} // namespace sala::sym::mem::ops
