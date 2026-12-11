#pragma once

#include "exec/fixture/executor.hpp"
#include "exec/fixture/path_allocations.hpp"

#include <vector>


namespace sala::sym::test
{

struct ConstantInitializationFixture : ExecutorFixture
{
    using ExecutorFixture::ExecutorFixture;

    static std::vector< u8 > pattern( u32 size )
    {
        std::vector< u8 > bytes( size );
        for ( u32 i = 0; i < size; ++i )
            bytes[ i ] = static_cast< u8 >( 17 + 37 * i );

        return bytes;
    }

    u32 bytes_constant( view< u8 > bytes )
    {
        const auto index = static_cast< u32 >( program.constants().size() );
        auto &constant = program.push_back_constant();
        for ( const auto byte : bytes )
            constant.push_back_byte( byte );

        return index;
    }

    void empty_main()
    {
        emit( function(), 0, Opcode::RET );
    }

    void check_constant( u32 index, view< u8 > expected ) const
    {
        const auto &snapshot = state();
        const auto base = snapshot.globals().constants.at( index ).numeral_u64();
        SYMSALA_CHECK( base.has_value() );

        const auto &bytes = storage( snapshot );
        for ( u64 i = 0; i < expected.size(); ++i )
        {
            const auto cell = bytes.read( *base + i );
            SYMSALA_CHECK( cell.initialized.is_true() );
            SYMSALA_CHECK_EQUAL( {
                .actual = cell.value.numeral_u64(),
                .expected = expected[ i ]
            } );
        }
    }

    u64 scalar( const Expr &address, u32 bytes ) const
    {
        const auto base = address.numeral_u64();
        SYMSALA_CHECK( base.has_value() );
        SYMSALA_CHECK( bytes <= sizeof( u64 ) );

        const auto &backing = storage( state() );
        u64 value = 0;
        for ( u32 i = 0; i < bytes; ++i )
        {
            const auto cell = backing.read( *base + i );
            SYMSALA_CHECK( cell.initialized.is_true() );
            const auto byte = cell.value.numeral_u64();
            SYMSALA_CHECK( byte.has_value() );
            value |= *byte << ( 8 * i );
        }

        return value;
    }
};

} // namespace sala::sym::test
