#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Expr > load( Expr::Context &ctx, TargetLayout layout,
    Memory::State &&state, const Expr &pointer, const Memory::LoadSpec &spec )
{
    using Step = Memory::Step< Expr >;
    using ERR = ErrorResult;

    check_expr( ctx, pointer );
    check_expr( ctx, spec.enable );

    ASSERT( spec.enable.is_bool(), "load enable must be boolean" );

    const auto enable = spec.enable.simplify();
    auto guard = ctx.bool_val( true );

    if ( !enable.is_true() )
    {
        ASSERT( spec.fallback.has_value(), "conditional load requires a fallback" );
        check_expr( ctx, *spec.fallback );
        ASSERT( spec.fallback->is_bv() );
        ASSERT( spec.access.value_bits == 0 || spec.fallback->width() == spec.access.value_bits,
            "load fallback must match the access width" );
    }

    if ( enable.is_false() )
        return Step::success( guard, std::move( state ), *spec.fallback );

    const auto &data = memory_data( state );
    const auto checked = check_access( data, layout, pointer, spec.access, AccessKind::Read );

    if ( const auto *fault = std::get_if< Fault >( &checked ) )
        return disabled_or_failure< Expr >( std::move( state ), enable,
            *fault, spec.fallback );

    if ( const auto *incomplete = std::get_if< mem::Incomplete >( &checked ) )
        return disabled_or_failure< Expr >( std::move( state ), enable,
            *incomplete, spec.fallback );

    const auto address = std::get< u64 >( checked );

    Expr value;
    for ( u64 i = spec.access.byte_extent; i > 0; --i )
    {
        const auto &cell = data.storage.read( address + i - 1 );
        if ( std::holds_alternative< std::monostate >( cell ) )
        {
            auto error = ERR::Uninitialized( "read of an uninitialized byte" );
            return disabled_or_failure< Expr >( std::move( state ),
                enable, error, spec.fallback );
        }

        const auto *native = std::get_if< u8 >( &cell );

        Expr byte = native
            ? ctx.bv_val( *native, 8 )
            : std::get< Expr >( cell );

        value = value.valid()
            ? ctx.make( Expr::Op::Concat, value, byte )
            : std::move( byte );
    }

    if ( spec.access.sub_byte == SubBytePolicy::LowBit )
        value = ctx.make( Expr::Op::Extract, value, 0, 0 );

    if ( !enable.is_true() )
        value = ctx.make( Expr::Op::Ite, enable, value, *spec.fallback );

    return Step::success( guard, std::move( state ), value.simplify() );
}

} // namespace sala::sym::mem::ops
