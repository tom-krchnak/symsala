#pragma once

#include "core/config.hpp"
#include "core/layout.hpp"
#include "core/types.hpp"
#include "expr/expr.hpp"
#include "mem/state.hpp"
#include "mem/step.hpp"
#include "mem/types.hpp"


namespace sala::sym
{

struct Unit {};

namespace mem
{

enum class SubBytePolicy
{
    ByteMultiple,
    LowBit,
};

struct AccessSpec
{
    u64 value_bits  = 0;
    u64 byte_extent = 0;
    u64 alignment   = 1;

    AccessKind kind = AccessKind::Read;
    ByteOrder byte_order = ByteOrder::TargetDefault;
    SubBytePolicy sub_byte = SubBytePolicy::ByteMultiple;
};

struct LoadSpec
{
    AccessSpec access { .kind = AccessKind::Read };
    Expr enable;
    opt< Expr > fallback;
};

struct StoreSpec
{
    AccessSpec access { .kind = AccessKind::Write };
    Expr enable;
};

enum class OverlapPolicy
{
    Disallow,
    Allow,
};

struct Allocation
{
    mem::ObjectId object;
    Expr base;
};


struct Memory
{
    template< typename T >
    using Step = mem::Step< State, T >;

    explicit Memory( Expr::Context &, TargetLayout layout = {} );

    Expr::Context &expr_ctx() const { return _context; }
    TargetLayout layout() const { return _layout; }

    Expr null_ptr() const;

    State initial() const;

    State fork( const State &state ) const { return state; }

    Step< Allocation > allocate( State &&, const AllocRequest & ) const;

    bool allocate_stack_batch( State &, mem::ScopeId, view< u64 > sizes,
        std::vector< Expr > &addresses ) const;
    bool allocate_stack_batch( State &, mem::ScopeId, view< u64 > sizes,
        std::vector< u64 > &addresses ) const;
    Step< Unit > deallocate( State &&, const Pointer & ) const;
    Step< Pointer > reallocate( State &&, const Pointer &, const Extent & ) const;

    Step< Value > load( State &&, const Pointer &, const LoadSpec &, view< Expr > path = {} ) const;
    opt< Value > try_load_native( const State &, const Pointer &, const LoadSpec & ) const;
    Step< Unit > store( State &&, const Pointer &, const Value &, const StoreSpec &,
        view< Expr > path = {} ) const;

    Step< Unit > copy( State &&, const Pointer &dst,
        const Pointer &src, const Extent &, OverlapPolicy ) const;
    Step< Unit > fill( State &&, const Pointer &,
        const ByteValue &, const Extent & ) const;

    Step< Unit > symbolize( State &&, const Pointer &, const Extent & ) const;

    State retire_scope( State &&, mem::ScopeId ) const;

private:

    Expr::Context &_context;
    TargetLayout _layout;
};

} // namespace mem

ptr< mem::Memory > make_memory( const Program &program,
    const ExecConfig &config, Expr::Context &context );

} // namespace sala::sym
