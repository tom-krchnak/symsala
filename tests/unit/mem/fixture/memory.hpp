#pragma once

#include "framework.hpp"
#include "mem/memory.hpp"


namespace sala::sym::test
{

struct MemoryFixture
{
    explicit MemoryFixture( unsigned pointer_bits )
        : memory( ctx, TargetLayout{ .ptr_bits = pointer_bits } )
        , state( memory.initial() )
    {}

    template< typename T >
    static mem::Success< mem::State, T > &success( mem::Memory::Step< T > &step, u64 index = 0 )
    {
        SYMSALA_CHECK( step[ index ].guard.is_bool() );
        SYMSALA_CHECK_EQUAL( step.precision.kind, mem::Precision::Exact );

        auto *result = std::get_if< mem::Success< mem::State, T > >( &step[ index ].result );

        SYMSALA_CHECK( result );

        return *result;
    }

    template< typename T >
    static T accept( mem::State &state, mem::Memory::Step< T > step )
    {
        SYMSALA_CHECK_EQUAL( step.size(), 1u );
        SYMSALA_CHECK( step.first.guard.is_true() );
        const auto precision = step.precision.kind;
        SYMSALA_CHECK_EQUAL( precision, mem::Precision::Exact );

        auto *success = std::get_if< mem::Success< mem::State, T > >( &step.first.result );
        SYMSALA_CHECK( success );
        state = std::move( success->state );
        return std::move( success->value );
    }

    template< typename T >
    void fault( const mem::Memory::Step< T > &step, mem::FaultKind expected ) const
    {
        SYMSALA_CHECK_EQUAL( step.size(), 1u );
        SYMSALA_CHECK( step.first.guard.is_true() );
        const auto *fault = std::get_if< mem::Fault >( &step.first.result );
        SYMSALA_CHECK( fault );
        SYMSALA_CHECK_EQUAL( fault->kind, expected );
    }

    template< typename T >
    void incomplete( const mem::Memory::Step< T > &step,
        mem::IncompleteReason expected = mem::IncompleteReason::Unsupported ) const
    {
        SYMSALA_CHECK_EQUAL( step.size(), 1u );
        SYMSALA_CHECK( step.first.guard.is_true() );
        const auto *error = std::get_if< mem::Incomplete >( &step.first.result );
        SYMSALA_CHECK( error );
        SYMSALA_CHECK_EQUAL( error->kind, expected );
    }

    Expr pointer( u64 address )
    {
        return ctx.bv_val( address, memory.layout().ptr_bits );
    }

    Expr offset( const Expr &address, u64 bytes )
    {
        return ctx.make( Expr::Op::Add, address, pointer( bytes ) );
    }

    Expr allocate( u64 size, mem::StorageDuration duration = mem::StorageDuration::Heap,
        mem::InitialContents contents = mem::InitialContents::Zero )
    {
        auto scope = duration == mem::StorageDuration::Stack
            ? opt< mem::ScopeId >( 1 )
            : opt< mem::ScopeId >{};

        mem::AllocRequest request{ .size = pointer( size ), .duration = duration,
            .scope = scope, .contents = contents };

        return accept( state, memory.allocate( std::move( state ), request ) ).base;
    }

    Expr allocate_stack( u64 size, mem::ScopeId scope,
        mem::InitialContents contents = mem::InitialContents::Zero )
    {
        mem::AllocRequest request{ .size = pointer( size ),
            .duration = mem::StorageDuration::Stack,
            .scope = scope, .contents = contents };
        return accept( state, memory.allocate( std::move( state ), request ) ).base;
    }

    void retire_scope( mem::ScopeId scope )
    {
        state = memory.retire_scope( std::move( state ), scope );
    }

    mem::LoadSpec load_spec( u64 bytes )
    {
        return mem::LoadSpec{ .access = { .value_bits = bytes * 8, .byte_extent = bytes },
            .enable = ctx.bool_val( true ) };
    }

    mem::StoreSpec store_spec( u64 bytes )
    {
        return mem::StoreSpec{ .access = { .value_bits = bytes * 8, .byte_extent = bytes,
            .kind = mem::AccessKind::Write }, .enable = ctx.bool_val( true ) };
    }

    Expr load( const Expr &address, u64 bytes )
    {
        return accept( state, memory.load( std::move( state ), address, load_spec( bytes ) ) );
    }

    void store( const Expr &address, const Expr &value )
    {
        accept( state, memory.store( std::move( state ), address, value,
            store_spec( value.width() / 8 ) ) );
    }

    void copy( const Expr &dst, const Expr &src, u64 bytes,
        mem::OverlapPolicy overlap = mem::OverlapPolicy::Disallow )
    {
        accept( state, memory.copy( std::move( state ),
            dst, src, pointer( bytes ), overlap ) );
    }

    void fill( const Expr &dst, const Expr &value, u64 bytes )
    {
        accept( state, memory.fill( std::move( state ), dst, value, pointer( bytes ) ) );
    }

    void symbolize( const Expr &dst, u64 bytes )
    {
        accept( state, memory.symbolize( std::move( state ), dst, pointer( bytes ) ) );
    }

    Expr reallocate( const Expr &address, u64 bytes )
    {
        return accept( state, memory.reallocate( std::move( state ), address, pointer( bytes ) ) );
    }

    void deallocate( const Expr &address )
    {
        accept( state, memory.deallocate( std::move( state ), address ) );
    }

    smt::Context owner{ smt::ProviderKind::Z3 };
    Expr::Context &ctx = owner.terms();
    smt::SolverFactory &solvers = owner.solvers();
    mem::Memory memory;
    mem::State state;
};

} // namespace sala::sym::test
