#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"


namespace sala::sym::mem::ops
{

inline Expr scalar_byte_origin( const Expr &byte, u64 offset, u64 width )
{
    const bool corresponding_extract = byte.op() == Expr::Op::Extract
        && byte.parameter( 0 ) == offset * 8 + 7
        && byte.parameter( 1 ) == offset * 8;
    if ( !corresponding_extract )
        return {};

    auto source = byte.child( 0 );
    return source.width() == width ? std::move( source ) : Expr{};
}

inline Memory::Step< Expr > load( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &pointer, const LoadSpec &spec, view< Expr > path )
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

    const auto &data = memory_data( std::as_const( state ) );
    const auto checked = check_access( data, layout, pointer,
        spec.access, AccessKind::Read, path );

    if ( !checked.has_value() )
        return disabled_or_failure< Expr >( std::move( state ), enable,
            checked.error(), spec.fallback );

    const auto &access = checked.value();
    const auto address = access.address;
    if ( access.allocation.valid.is_false() )
    {
        const auto disabled_value = spec.fallback.value_or(
            ctx.bv_zero( spec.access.value_bits ) );

        return guard_access( Step::success( guard, std::move( state ),
            disabled_value ), access.allocation, enable );
    }

    const auto native = address && spec.access.byte_extent <= 8
        ? data.storage.read_native( *address, spec.access.byte_extent )
        : opt< u64 >{};
    if ( native )
    {
        const bool low_bit = spec.access.sub_byte == SubBytePolicy::LowBit;
        auto value = ctx.bv_val( low_bit ? *native & 1 : *native,
            low_bit ? 1 : spec.access.byte_extent * 8 );

        if ( !enable.is_true() )
            value = ite( enable, value, *spec.fallback ).simplify();

        return guard_access( Step::success( guard, std::move( state ), value ),
            access.allocation, enable );
    }

    auto object = access.object;
    const bool try_storage_only = !address && !access.window
        && !data.storage.is_array() && spec.access.alignment != 1;
    if ( try_storage_only )
    {
        object = ObjectRange::find( data.allocator, pointer,
            spec.access.byte_extent, AccessKind::Read, path );
    }

    if ( object )
        memory_data( state ).storage.localize( *object );

    const auto &storage = memory_data( std::as_const( state ) ).storage;
    Expr value;
    Expr whole;
    const bool retain_scalar = spec.access.byte_extent > 1
        && ( storage.is_array() || !address );
    auto initialized = ctx.bool_val( true );

    const auto read_byte = [ & ]( u64 offset )
    {
        if ( address )
            return storage.read( *address + offset );
        if ( access.window && !storage.is_array() )
            return access.window->read( storage, offset );
        if ( object )
            return storage.read_local( *object, offset );

        return memory_data( state ).storage.read(
            pointer + ctx.bv_val( offset, layout.ptr_bits ) );
    };

    for ( u64 i = spec.access.byte_extent; i > 0; --i )
    {
        auto cell = read_byte( i - 1 );
        if ( cell.initialized.is_false() )
            initialized = cell.initialized;
        else if ( !cell.initialized.is_true() )
            initialized = ( initialized && cell.initialized ).simplify();

        if ( initialized.is_false() )
        {
            auto error = Uninitialized( "read of an uninitialized byte" );
            return guard_access( disabled_or_failure< Expr >( std::move( state ),
                enable, error, spec.fallback ), access.allocation, enable );
        }

        const auto offset = i - 1;
        if ( !value.valid() )
        {
            if ( retain_scalar )
            {
                whole = scalar_byte_origin( cell.value,
                    offset, spec.access.value_bits );
            }

            value = std::move( cell.value );
            continue;
        }

        if ( whole.valid() )
        {
            const auto origin = scalar_byte_origin( cell.value,
                offset, spec.access.value_bits );
            if ( origin.valid() && origin.identical( whole ) )
                continue;

            value = whole.extract( spec.access.value_bits - 1, i * 8 );
            whole = {};
        }

        value = concat( value, cell.value );
    }

    if ( whole.valid() )
        value = whole;

    if ( spec.access.sub_byte == SubBytePolicy::LowBit )
        value = extract( value, 0, 0 );

    if ( !enable.is_true() )
        value = ite( enable, value, *spec.fallback );

    const auto finish_value = [ & ]()
    {
        return whole.valid() && enable.is_true() ? value : value.simplify();
    };

    if ( !initialized.is_true() )
    {
        const auto failure = ( enable && !initialized ).simplify();

        auto step = Step::uninitialized( failure, "read of an uninitialized byte" );
        step.add_success( ( !failure ).simplify(),
            std::move( state ), finish_value() );

        return guard_access( std::move( step ), access.allocation, enable );
    }

    return guard_access( Step::success( guard, std::move( state ),
        finish_value() ), access.allocation, enable );
}

} // namespace sala::sym::mem::ops
