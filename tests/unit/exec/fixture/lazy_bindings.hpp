#pragma once

#include "framework.hpp"
#include "exec/state.hpp"
#include "mem/data.hpp"
#include "mem/memory.hpp"
#include "smt/context.hpp"


namespace sala::sym::test
{

struct LazyBindingsFixture
{
    explicit LazyBindingsFixture( u32 bits )
        : owner( smt::ProviderKind::Z3 ), ctx( owner.terms() ),
          memory( ctx, TargetLayout{ .ptr_bits = bits } ), state( memory.initial() )
    {}

    ref< exec::FrameBindings > bindings( const std::vector< u64 > &bases,
        u64 parameters = 1 )
    {
        auto result = make_ref< exec::FrameBindings >();
        result->reserve( parameters, bases.size() - parameters );
        result->bind_concrete( bases, parameters, ctx.bv_zero( memory.layout().ptr_bits ) );
        return result;
    }

    smt::Context owner;
    Expr::Context &ctx;
    mem::Memory memory;
    mem::State state;
};

} // namespace sala::sym::test
