#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Expr > load( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &pointer, const LoadSpec &spec )
{
    using Step = Memory::Step< Expr >;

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

    if ( !checked.has_value() )
        return disabled_or_failure< Expr >( std::move( state ), enable,
            checked.error(), spec.fallback );

    const auto address = checked.value();

    Expr value;
    auto initialized = ctx.bool_val( true );

    for ( u64 i = spec.access.byte_extent; i > 0; --i )
    {
        auto cell = data.storage.read( address + i - 1 );
        initialized = ctx.make( Expr::Op::And, initialized, cell.initialized ).simplify();

        if ( initialized.is_false() )
        {
            auto error = Uninitialized( "read of an uninitialized byte" );
            return disabled_or_failure< Expr >( std::move( state ),
                enable, error, spec.fallback );
        }

        value = value.valid()
            ? ctx.make( Expr::Op::Concat, value, cell.value )
            : std::move( cell.value );
    }

    if ( spec.access.sub_byte == SubBytePolicy::LowBit )
        value = ctx.make( Expr::Op::Extract, value, 0, 0 );

    if ( !enable.is_true() )
        value = ctx.make( Expr::Op::Ite, enable, value, *spec.fallback );

    if ( !initialized.is_true() )
    {
        const auto failure = ctx.make( Expr::Op::And, enable,
            ctx.make( Expr::Op::Not, initialized ) ).simplify();

        auto step = Step::uninitialized( failure, "read of an uninitialized byte" );
        step.add_success( ctx.make( Expr::Op::Not, failure ).simplify(),
            std::move( state ), value.simplify() );

        return step;
    }

    return Step::success( guard, std::move( state ), value.simplify() );
}

} // namespace sala::sym::mem::ops
