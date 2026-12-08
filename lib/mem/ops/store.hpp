#pragma once

#include "mem/ops/utils.hpp"
#include "expr/context.hpp"

namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > store( Expr::Context &ctx, TargetLayout layout,
    State &&state, const Expr &pointer, const Expr &value,
    const StoreSpec &spec, view< Expr > path )
{
    using Step = Memory::Step< Unit >;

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
        auto error = Unsupported( "stored value width does not match the access" );
        return disabled_or_failure< Unit >( std::move( state ), enable, error, Unit{} );
    }

    const auto checked = check_access( memory_data( std::as_const( state ) ),
        layout, pointer, spec.access, AccessKind::Write, path );

    if ( !checked.has_value() )
        return disabled_or_failure< Unit >( std::move( state ), enable, checked.error(), Unit{} );

    const auto &access = checked.value();
    const auto address = access.address;
    if ( access.allocation.valid.is_false() )
    {
        return guard_access( Step::success( ctx.bool_val( true ),
            std::move( state ), Unit{} ), access.allocation, enable );
    }

    State disabled;
    if ( !enable.is_true() )
        disabled = state;

    auto &data = memory_data( state );
    auto stored = spec.access.sub_byte == SubBytePolicy::LowBit
        ? zext( value, 7 ) : value;
    if ( !stored.is_numeral() )
        stored = stored.simplify();

    const bool concrete = stored.is_numeral();
    const auto native = address && spec.access.byte_extent <= 8
            && stored.width() == spec.access.byte_extent * 8
        ? stored.numeral_u64() : opt< u64 >{};

    const bool patched = access.window
        && access.window->try_store( data.storage, stored );
    auto object = access.object;
    const bool try_storage_only = !address && !patched && !data.storage.is_array()
        && ( access.window || spec.access.alignment != 1 );
    if ( try_storage_only )
    {
        object = ObjectRange::find( data.allocator, pointer,
            spec.access.byte_extent, AccessKind::Write, path );
    }

    if ( object )
        data.storage.localize( *object );

    for ( u64 i = 0; !patched && i < spec.access.byte_extent; ++i )
    {
        if ( native )
        {
            const auto byte = static_cast< u8 >( *native >> ( i * 8 ) );
            data.storage.write( *address + i, byte );
            continue;
        }

        auto byte = extract( stored, i * 8 + 7, i * 8 );
        if ( concrete )
            byte = byte.simplify();

        if ( address )
        {
            if ( const auto native = byte.numeral_u64() )
                data.storage.write( *address + i, static_cast< u8 >( *native ) );
            else
                data.storage.write( *address + i, std::move( byte ) );
        }
        else
        {
            const StorageByte cell{ std::move( byte ), ctx.TRUE };
            if ( object )
                data.storage.write_local( *object, i, cell );
            else
                data.storage.write( pointer + ctx.bv_val( i, layout.ptr_bits ), cell );
        }
    }

    auto step = Step::success( enable, std::move( state ), Unit{} );
    if ( !enable.is_true() )
    {
        step.add_success( ( !enable ).simplify(),
            std::move( disabled ), Unit{} );
    }

    return guard_access( std::move( step ), access.allocation, enable );
}

} // namespace sala::sym::mem::ops
