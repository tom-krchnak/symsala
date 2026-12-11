#pragma once

#include "mem/ops/utils.hpp"


namespace sala::sym::mem::ops
{

inline Memory::Step< Unit > initialize_bytes( Expr::Context &ctx,
    TargetLayout layout, State &&state, const Expr &destination, view< u8 > bytes )
{
    using Step = Memory::Step< Unit >;

    const auto extent = ctx.bv_val( bytes.size(), 64 );
    const auto checked = check_write_range( ctx, layout,
        memory_data( std::as_const( state ) ), destination, extent );

    if ( !checked.has_value() )
        return Step::failure( ctx.TRUE, checked.error() );

    if ( bytes.empty() )
        return Step::success( ctx.TRUE, std::move( state ), Unit{} );

    auto &storage = memory_data( state ).storage;
    const auto base = checked.value().address;
    for ( u64 i = 0; i < bytes.size(); ++i )
        storage.write( base + i, bytes[ i ] );

    return Step::success( ctx.TRUE, std::move( state ), Unit{} );
}

} // namespace sala::sym::mem::ops
