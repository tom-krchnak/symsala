#pragma once

#include "exec/fixture/nondet.hpp"
#include "expr/fixture/floating.hpp"


namespace sala::sym::test
{

struct FloatingConversionFixture : NondetFixture
{
    using NondetFixture::NondetFixture;

    u32 integer_constant( u64 low, u32 bytes )
    {
        const auto index = static_cast< u32 >( program.constants().size() );
        auto &value = program.push_back_constant();
        for ( u32 i = 0; i < bytes; ++i )
            value.push_back_byte( i < 8 ? static_cast< u8 >( low >> ( i * 8 ) ) : 0 );
        return index;
    }

    Expr result_value( const exec::State &state, u32 slot, u32 bytes )
    {
        const auto base = *state.globals().statics.at( slot ).numeral_u64();
        const auto high = storage( state ).read( base + bytes - 1 );
        SYMSALA_CHECK( high.initialized.is_true() );
        auto result = high.value;
        for ( u32 i = bytes - 1; i > 0; --i )
        {
            const auto byte = storage( state ).read( base + i - 1 );
            SYMSALA_CHECK( byte.initialized.is_true() );
            result = concat( result, byte.value );
        }
        return result.simplify();
    }

    u32 conversion( Opcode opcode, u64 raw, u32 source_bytes, u32 target_bytes, bool sign )
    {
        const auto main = function( "main" );
        const auto slot = global( target_bytes );
        const auto input = integer_constant( raw, source_bytes );
        const auto marker = integer_constant( 55, target_bytes );
        emit( main, 0, Opcode::COPY, "sc", { slot, marker } );
        emit( main, 0, opcode, "sc", { slot, input }, sign ? "s" : "u" );
        emit( main, 0, Opcode::RET );
        return slot;
    }
};

} // namespace sala::sym::test
