#pragma once

#include "mem/ops/utils.hpp"

#include <vector>


namespace sala::sym::mem::ops
{

inline Memory::Step< Expr > reallocate_symbolic( Expr::Context &ctx,
    TargetLayout layout, State &&state, const Expr &pointer, const Expr &extent )
{
    using Step = Memory::Step< Expr >;

    const auto bits = layout.ptr_bits;
    const auto null = ctx.bv_zero( bits );
    const auto empty = ( extent == ctx.bv_zero( extent.width() ) ).simplify();

    const auto fits_width = extent.width() <= bits
        ? ctx.TRUE
        : ule( extent, zext( ctx.bv_ones( bits ), extent.width() - bits ) );

    const auto size = extent.width() < layout.ptr_bits
        ? zext( extent, layout.ptr_bits - extent.width() )
        : extract( extent, layout.ptr_bits - 1, 0 );

    auto allocator = memory_data( std::as_const( state ) ).allocator;
    allocator.promote( ctx, layout );

    struct Target
    {
        Expr guard;
        Expr size;
        bool retire;
    };

    std::vector< Target > targets{ { pointer == null, null, false } };
    auto valid = targets.front().guard;

    for ( const auto &allocation : allocator.symbolic().allocations() )
    {
        if ( allocation.duration != StorageDuration::Heap )
            continue;

        auto match = ( allocation.present && allocation.alive
            && pointer == allocation.base ).simplify();
        if ( match.is_false() )
            continue;

        valid = valid || match;
        targets.push_back( { std::move( match ), allocation.size, true } );
    }

    opt< Step > result;
    auto add = [ & ]( Step arm )
    {
        arm.first.guard = arm.first.guard.simplify();

        if ( arm.first.guard.is_false() )
            return;
        if ( result )
            result->add( std::move( arm.first ) );
        else
            result.emplace( std::move( arm ) );
    };

    add( Step::invalid_free( !valid,
        "realloc requires a live heap allocation base" ) );
    add( Step::resource_limit( valid && !fits_width,
        "reallocation extent exceeds address space" ) );

    for ( const auto &target : targets )
    {
        const auto zero = ( target.guard && empty ).simplify();
        if ( !zero.is_false() )
        {
            auto released = state;
            if ( target.retire )
            {
                auto &alloc = memory_data( released ).allocator;
                alloc.promote( ctx, layout );

                // The target guard already proves deallocation is valid.
                (void) alloc.symbolic().deallocate( pointer );
            }

            add( Step::success( zero, std::move( released ), null ) );
        }

        const auto nonempty = ( target.guard && !empty && fits_width ).simplify();
        if ( nonempty.is_false() )
            continue;

        auto replacement = state;
        auto &data = memory_data( replacement );
        data.allocator.promote( ctx, layout );
        const auto allocated = data.allocator.symbolic()
            .allocate( AllocRequest{ .size = size } );

        if ( !allocated.has_value() )
        {
            add( Step::failure( nonempty, allocated.error() ) );
            continue;
        }

        const auto &placement = allocated.value();
        const auto copied = ite( ule( target.size, size ),
            target.size, size ).simplify();

        if ( !copied.identical( null ) )
        {
            data.storage.promote();
            data.storage.array().copy( placement.base, pointer, copied );
        }

        if ( target.retire )
            (void) data.allocator.symbolic().deallocate( pointer );

        add( Step::success( nonempty && placement.guard,
            std::move( replacement ), placement.base ) );
        add( Step::resource_limit( nonempty && !placement.guard,
            "allocation size exceeds address space" ) );
    }

    ASSERT( result.has_value(), "realloc outcomes must cover the request" );
    return std::move( *result );
}

} // namespace sala::sym::mem::ops
