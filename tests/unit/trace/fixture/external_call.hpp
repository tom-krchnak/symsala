#pragma once

#include "exec/fixture/external_heap.hpp"
#include "fixture/directory.hpp"


namespace sala::sym::test
{

struct ExternalCallTraceFixture : ExternalHeapFixture
{
    ExternalCallTraceFixture( u32 bits, const std::string &name )
        : ExternalHeapFixture( bits )
    {
        const auto ptr = pointer_bytes();
        main = function( "main", { ptr } );
        result_slot = global( ptr );
        const auto marker = global( ptr );
        const auto one = constant( 1, ptr );

        emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        if ( name == "calloc" )
        {
            config.alloc_failure = AllocFail::MayFail;
            const auto callee = heap_function( name );
            emit( main, 0, Opcode::CALL, "flcc", { callee, 0, one, one } );
        }
        else
        {
            const auto callee = external( name );
            emit( main, 0, Opcode::CALL, "f", { callee } );
        }

        emit( main, 0, Opcode::COPY, "sc", { marker, one } );
        emit( main, 0, Opcode::RET );

        cover_error_call();
        external( "reach_error" );
    }

    TemporaryDirectory files;
    u32 main, result_slot;
};

} // namespace sala::sym::test
