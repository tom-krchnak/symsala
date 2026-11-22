#pragma once

#include "core/config.hpp"
#include "core/layout.hpp"
#include "core/types.hpp"
#include "expr/expr.hpp"
#include "mem/state.hpp"
#include "mem/step.hpp"


namespace sala::sym
{

struct Unit {};

using Extent = Expr;

enum class StorageDuration
{
    Global,
    Stack,
    Heap,
};

enum class InitialContents
{
    Uninitialized,
    Zero,
    Symbolic,
};

struct Permissions
{
    bool read = true;
    bool write = true;

    bool operator==( const Permissions & ) const = default;
};

struct AllocRequest
{
    Extent size;
    u64 alignment = 1;

    StorageDuration duration = StorageDuration::Heap;
    opt< mem::ScopeId > scope;
    InitialContents contents = InitialContents::Uninitialized;
    Permissions permissions;
};

enum class AccessKind
{
    Read,
    Write,
};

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

template< typename Value >
struct LoadSpec
{
    AccessSpec access { .kind = AccessKind::Read };
    Expr enable;
    opt< Value > fallback;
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

template< typename Pointer >
struct Allocation
{
    mem::ObjectId object;
    Pointer base;
};


struct Memory
{

    using State         = mem::State;
    using Pointer       = Expr;
    using Value         = Expr;
    using Extent        = sym::Extent;
    using ByteValue     = Expr;
    using AllocResult   = Allocation< Pointer >;
    using LoadSpec      = sym::LoadSpec< Value >;

    template< typename T >
    using Step = mem::Step< State, T >;

    explicit Memory( Expr::Context &, TargetLayout layout = {} );

    Expr::Context &expr_ctx() const { return _context; }
    TargetLayout layout() const { return _layout; }

    State initial() const;

    State fork( const State &state ) const { return state; }

    Step< AllocResult > allocate( State &&, const AllocRequest & ) const;
    Step< Unit > deallocate( State &&, const Pointer & ) const;
    Step< Pointer > reallocate( State &&, const Pointer &, const Extent & ) const;

    Step< Value > load( State &&, const Pointer &, const LoadSpec & ) const;
    Step< Unit > store( State &&, const Pointer &, const Value &, const StoreSpec & ) const;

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


ptr< Memory > make_memory( const sala::Program &program,
    const ExecConfig &config, Expr::Context &context );

} // namespace sala::sym
