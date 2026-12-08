#pragma once

#include "mem/fixture/symbolic_pointer.hpp"

namespace sala::sym::test
{

struct ObjectStorageFixture : SymbolicPointerFixture
{
    using SymbolicPointerFixture::SymbolicPointerFixture;

    mem::State flat_copy( const mem::State &original )
    {
        auto flat = memory.fork( original );
        storage( flat ).promote();
        return flat;
    }

    template< typename T >
    auto &granted( mem::Memory::Step< T > &step, u64 n = 0 )
    {
        for ( u64 i = 0; i < step.size(); ++i )
        {
            if ( step[ i ].is_success() && n-- == 0 )
                return step[ i ];
        }

        throw ERROR( "missing successful outcome" );
    }

    template< typename T >
    void same_guards( const mem::Memory::Step< T > &a,
        const mem::Memory::Step< T > &b )
    {
        check_partition( a );
        check_partition( b );
        check_equivalent( {
            .actual = success_guard( a ),
            .expected = success_guard( b ),
        } );

        using K = mem::FaultKind;
        constexpr std::array kinds =
        {
            K::InvalidAccess, K::OutOfBounds, K::UseAfterLifetime,
            K::PermissionDenied, K::Misaligned, K::Uninitialized,
            K::OverlappingCopy
        };

        for ( auto k : kinds )
        {
            check_equivalent( {
                .actual = fault_guard( a, k ),
                .expected = fault_guard( b, k ),
            } );
        }
    }

    void same_bytes( const mem::State &a, const mem::State &b )
    {
        auto l = memory.fork( a );
        auto r = memory.fork( b );
        const auto probe = symbolic_pointer( "arbitrary_absolute_address" );

        check_byte( {
            .actual = storage( l ).read( probe ),
            .expected = storage( r ).read( probe ),
        } );
    }

    void compare_load( const mem::State &a, const mem::State &b,
        const Expr &ptr, const mem::LoadSpec &spec )
    {
        const auto l = memory.load( memory.fork( a ), ptr, spec, path );
        const auto r = memory.load( memory.fork( b ), ptr, spec, path );
        same_guards( l, r );

        for ( u64 i = 0; i < l.size(); ++i )
        {
            for ( u64 j = 0; j < r.size(); ++j )
            {
                if ( l[ i ].is_success() && r[ j ].is_success() )
                {
                    const auto overlap = l[ i ].guard && r[ j ].guard;
                    check_equivalent( {
                        .actual = overlap && l[ i ].value() != r[ j ].value(),
                        .expected = ctx.FALSE,
                    } );
                }
            }
        }
    }
};

} // namespace sala::sym::test
