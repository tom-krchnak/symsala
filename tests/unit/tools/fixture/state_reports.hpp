#pragma once

#include "exec/fixture/executor.hpp"


namespace sala::sym::test
{

struct StateReportsFixture : ExecutorFixture
{
    explicit StateReportsFixture( u32 bits )
        : ExecutorFixture( bits )
    {
        config.fold_branches = false;
        config.search.strategy = search::Strategy::BFS;
        const auto main = function( "main", { 4, pointer_bytes() } );
        const auto input = function( "__VERIFIER_nondet_uint", {}, { pointer_bytes() } );

        program.function_ref( input ).set_external( true );
        const auto slow = block( main ), fast = block( main );
        emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        emit( main, 0, Opcode::BRANCH, "l", { 0 } );
        auto &source = program.function_ref( main ).basic_block_ref( 0 );
        source.push_back_successor( slow );
        source.push_back_successor( fast );

        for ( u32 i = 0; i < 8; ++i )
            emit( main, slow, Opcode::NOP );

        emit( main, slow, Opcode::HALT );
        emit( main, fast, Opcode::__INVALID__ );
    }
};

} // namespace sala::sym::test
