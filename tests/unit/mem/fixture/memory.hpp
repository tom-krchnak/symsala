#pragma once

#include "framework.hpp"
#include "mem/memory.hpp"
#include "mem/fixture/step_inspection.hpp"
#include "mem/fixture/byte.hpp"
#include "fixture/helpers.hpp"
#include "fixture/memory_inspection.hpp"


namespace sala::sym::test
{

struct MemoryFixture : MemoryInspection
{
    using MemoryInspection::allocator;
    using MemoryInspection::live_base;
    using MemoryInspection::storage;

    mem::Allocator &allocator()
    {
        return allocator( state );
    }

    const mem::Allocator &allocator() const
    {
        return allocator( state );
    }

    mem::ByteStorage &storage()
    {
        return storage( state );
    }

    const mem::ByteStorage &storage() const
    {
        return storage( state );
    }

    u64 pointer_bytes() const
    {
        return test::pointer_bytes( memory.layout().ptr_bits );
    }

    Expr live_base( const mem::State &source, const Expr &base )
    {
        return MemoryInspection::live_base( source, memory.layout(), base );
    }

    Expr symbolic_pointer( std::string_view name = "address" )
    {
        return test::symbolic_pointer( ctx, memory.layout(), name );
    }

    mem::StorageByte byte( u64 value, bool initialized = true )
    {
        return { ctx.bv_val( value, 8 ), ctx.bool_val( initialized ) };
    }

    void check_byte( ByteComparison comparison )
    {
        test::check_byte( solvers, comparison );
    }


    explicit MemoryFixture( unsigned pointer_bits )
        : memory( ctx, TargetLayout{ .ptr_bits = pointer_bits } )
        , state( memory.initial() )
    {}

    template< typename T >
    static typename mem::Memory::Step< T >::Outcome &success(
        mem::Memory::Step< T > &step, u64 index = 0 )
    {
        SYMSALA_CHECK( step[ index ].guard.is_bool() );
        SYMSALA_CHECK( step[ index ].is_success() );

        return step[ index ];
    }

    template< typename T >
    static T accept( mem::State &state, mem::Memory::Step< T > step )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = step.size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( step.first.guard.is_true() );
        SYMSALA_CHECK( step.first.is_success() );

        state = std::move( step.first.state() );
        return std::move( step.first.value() );
    }

    struct FaultCheck
    {
        StepInspection step;
        mem::FaultKind expected;
    };

    void check_fault( FaultCheck request ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = request.step.outcomes,
            .expected = 1u,
        } );
        SYMSALA_CHECK( request.step.guard.is_true() );
        SYMSALA_CHECK( request.step.error );
        SYMSALA_CHECK( request.step.error->is_fault() );
        SYMSALA_CHECK_EQUAL( {
            .actual = request.step.error->fault().kind,
            .expected = request.expected,
        } );
    }

    struct IncompleteCheck
    {
        StepInspection step;
        mem::IncompleteKind expected = mem::IncompleteKind::Unsupported;
    };

    void check_incomplete( IncompleteCheck request ) const
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = request.step.outcomes,
            .expected = 1u,
        } );
        SYMSALA_CHECK( request.step.guard.is_true() );
        SYMSALA_CHECK( request.step.error );
        SYMSALA_CHECK( request.step.error->is_incomplete() );
        SYMSALA_CHECK_EQUAL( {
            .actual = request.step.error->incomplete().kind,
            .expected = request.expected,
        } );
    }

    Expr pointer( u64 address )
    {
        return ctx.bv_val( address, memory.layout().ptr_bits );
    }

    Expr offset( const Expr &address, u64 bytes )
    {
        return address + pointer( bytes );
    }

    Expr allocate( u64 size, mem::StorageDuration duration = mem::StorageDuration::Heap,
        mem::InitialContents contents = mem::InitialContents::Zero )
    {
        auto scope = duration == mem::StorageDuration::Stack
            ? opt< mem::ScopeId >( 1 )
            : opt< mem::ScopeId >{};

        mem::AllocRequest request
        {
            .size = pointer( size ),
            .duration = duration,
            .scope = scope,
            .contents = contents
        };

        auto step = memory.allocate( std::move( state ), request );
        return accept( state, std::move( step ) ).base;
    }

    Expr allocate_with_permissions( u64 bytes, mem::Permissions permissions,
        mem::InitialContents contents = mem::InitialContents::Zero )
    {
        mem::AllocRequest request
        {
            .size = pointer( bytes ),
            .contents = contents,
            .permissions = permissions,
        };

        auto step = memory.allocate( std::move( state ), request );
        return accept( state, std::move( step ) ).base;
    }

    Expr allocate_stack( u64 size, mem::ScopeId scope,
        mem::InitialContents contents = mem::InitialContents::Zero )
    {
        mem::AllocRequest request
        {
            .size = pointer( size ),
            .duration = mem::StorageDuration::Stack,
            .scope = scope, .contents = contents
        };

        auto step = memory.allocate( std::move( state ), request );
        return accept( state, std::move( step ) ).base;
    }

    void retire_scope( mem::ScopeId scope )
    {
        state = memory.retire_scope( std::move( state ), scope );
    }

    mem::LoadSpec load_spec( u64 bytes )
    {
        return mem::LoadSpec
        {
            .access =
            {
                .value_bits = bytes * 8,
                .byte_extent = bytes
            },
            .enable = ctx.bool_val( true )
        };
    }

    mem::StoreSpec store_spec( u64 bytes )
    {
        return mem::StoreSpec
        {
            .access =
            {
                .value_bits = bytes * 8,
                .byte_extent = bytes,
                .kind = mem::AccessKind::Write
            },
            .enable = ctx.bool_val( true )
        };
    }

    Expr load( const Expr &address, u64 bytes )
    {
        return accept( state, memory.load(
            std::move( state ), address, load_spec( bytes ) ) );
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
        accept( state, memory.fill(
            std::move( state ), dst, value, pointer( bytes ) ) );
    }

    void symbolize( const Expr &dst, u64 bytes )
    {
        accept( state, memory.symbolize(
            std::move( state ), dst, pointer( bytes ) ) );
    }

    Expr reallocate( const Expr &address, u64 bytes )
    {
        return accept( state, memory.reallocate(
            std::move( state ), address, pointer( bytes ) ) );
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
