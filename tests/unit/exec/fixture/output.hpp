#pragma once

#include "exec/fixture/strings.hpp"


namespace sala::sym::test
{

struct OutputFixture : StringsFixture
{
    using StringsFixture::StringsFixture;

    struct Call
    {
        u32 main;
        u32 callee;
        u32 slot;
    };

    Call prepare( const std::string &name, std::string_view format )
    {
        const auto ptr = pointer_bytes();
        const auto main = function( "main", { ptr, ptr, ptr, 4, 1 } );
        const auto callee = external( name, { ptr, ptr } );
        const auto slot = global( 4 );
        const auto marker = constant( 0x12345678, 4 );
        const auto source = text( format );
        emit( main, 0, Opcode::COPY, "sc", { slot, marker } );
        emit( main, 0, Opcode::ADDRESS, "ls", { 0, slot } );
        emit( main, 0, Opcode::ADDRESS, "lc", { 1, source } );
        return { main, callee, slot };
    }

    void target_after_input( u32 main, u32 block )
    {
        const auto input = external( "__VERIFIER_nondet_uint", { pointer_bytes() } );
        const auto target = external( "reach_error" );
        const auto value = constant( 17, 4 );
        emit( main, block, Opcode::ADDRESS, "ll", { 2, 3 } );
        emit( main, block, Opcode::CALL, "fl", { input, 2 } );
        const auto good = equal_branch( main, block, 3, value );
        emit( main, good, Opcode::CALL, "f", { target } );
    }
};

} // namespace sala::sym::test
