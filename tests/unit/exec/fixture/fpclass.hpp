#pragma once

#include "exec/fixture/nondet.hpp"
#include "expr/fixture/floating.hpp"


namespace sala::sym::test
{

struct FloatingClassFixture : NondetFixture
{
    FloatingClassFixture( u32 pointer_bits, FloatFormat format )
        : NondetFixture( pointer_bits ), format( format )
    {}

    struct ClassCase
    {
        u64 raw;
        u32 flag;
    };

    struct Expected
    {
        u32 slot;
        u64 value;
    };

    FloatFormat format;

    std::string name() const
    {
        return "__llvm_intrinsic__is_fpclass_" + std::to_string( format.width );
    }

    u32 intrinsic()
    {
        return external( name(), { pointer_bytes(), format.width / 8, 4 } );
    }

    auto classes() const
    {
        return std::array{
            ClassCase{ format.infinity | 1, 1 },
            ClassCase{ format.quiet_nan() | 1, 2 },
            ClassCase{ format.sign() | format.infinity, 4 },
            ClassCase{ format.sign() | format.one, 8 },
            ClassCase{ format.sign() | 1, 16 },
            ClassCase{ format.sign(), 32 },
            ClassCase{ 0, 64 },
            ClassCase{ 1, 128 },
            ClassCase{ format.one, 256 },
            ClassCase{ format.infinity, 512 },
            ClassCase{ format.sign() | format.infinity | 1, 1 },
            ClassCase{ format.sign() | format.quiet_nan() | 1, 2 }
        };
    }

    u32 literal_call( u32 main, u32 callee, u64 raw, u32 mask )
    {
        const auto slot = global( 2 );
        const auto marker = constant( 0x5aa5, 2 );
        const auto input = constant( raw, format.width / 8 );
        const auto flags = constant( mask, 4 );
        emit( main, 0, Opcode::COPY, "sc", { slot, marker } );
        emit( main, 0, Opcode::ADDRESS, "ls", { 0, slot } );
        emit( main, 0, Opcode::CALL, "flcc", { callee, 0, input, flags } );
        return slot;
    }

    u64 result_byte( u32 slot, u64 offset = 0 )
    {
        const auto base = *state().globals().statics.at( slot ).numeral_u64();
        const auto byte = storage( state() ).read( base + offset );
        SYMSALA_CHECK( byte.initialized.is_true() );
        const auto literal = byte.value.numeral_u64();
        SYMSALA_CHECK( literal.has_value() );
        return *literal;
    }
};

} // namespace sala::sym::test
