#pragma once

#include "core/program.hpp"
#include "exec/frame_bindings.hpp"
#include "mem/types.hpp"
#include "utils/chunked.hpp"

#include <utility>
#include <vector>


namespace sala::sym::exec
{

struct StackCheckpoint
{
    u64 token;
    u64 dynamic_count;
};

struct Frame
{
    ProgramLocation loc{};

    mem::ScopeId scope = 0;
    util::Chunked< mem::ScopeId, 32 > dynamic_scopes;
    util::Chunked< StackCheckpoint, 32 > checkpoints;

    ref< const FrameBindings > bindings;

    void restore_checkpoint( u64 index )
    {
        ASSERT( index < checkpoints.size(),
            "stack checkpoint index is out of bounds" );
        const auto count = checkpoints[ index ].dynamic_count;
        ASSERT( count <= dynamic_scopes.size(),
            "stack checkpoint is beyond the live dynamic scopes" );

        auto saved = checkpoints;
        saved.truncate( index + 1 );
        dynamic_scopes.truncate( count );
        checkpoints = std::move( saved );
    }

    const FrameBindings &addresses() const
    {
        static const FrameBindings empty;
        return bindings ? *bindings : empty;
    }

    const Expr &local_address( u64 index ) const
    {
        return addresses().local_address( index );
    }

    const Expr &parameter_address( u64 index ) const
    {
        return addresses().parameter_address( index );
    }

    const std::vector< Expr > &locals() const { return addresses().locals(); }
    const std::vector< Expr > &params() const { return addresses().params(); }
};

} // namespace sala::sym::exec
