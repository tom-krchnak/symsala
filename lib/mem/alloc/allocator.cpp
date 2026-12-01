#include "mem/alloc/allocator.hpp"

#include "expr/context.hpp"


namespace sala::sym::mem
{

void Allocator::promote( Expr::Context &ctx, TargetLayout layout )
{
    if ( is_symbolic() )
        return;

    const auto &source = concrete();
    const auto bits = layout.ptr_bits + 1;

    const auto cursor = [ & ]()
    {
        if ( source._next_address != 0 )
            return ctx.bv_val( source._next_address, bits );

        return ctx.bv_val( layout.max(), bits ) + ctx.bv_one( bits );
    };

    SymbolicAllocator candidate( ctx, layout, cursor(), source._next_object );
    for ( std::size_t i = 0; i < source.size(); ++i )
    {
        const auto allocation = source.describe( i );
        candidate.import( SymbolicAllocator::Allocation
        {
            .id = allocation.id,
            .base = ctx.bv_val( allocation.base, layout.ptr_bits ),
            .size = ctx.bv_val( allocation.size, layout.ptr_bits ),
            .present = ctx.bool_val( true ),
            .alive = ctx.bool_val( allocation.live ),
            .duration = allocation.duration,
            .scope = allocation.scope,
            .permissions = allocation.permissions
        } );
    }

    _allocator = std::move( candidate );
}

} // namespace sala::sym::mem
