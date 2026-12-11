#pragma once

#include "exec/fixture/branch_fold.hpp"
#include "exec/branch/fold_analysis.hpp"


namespace sala::sym::test
{

struct FoldSymbolFixture : BranchFoldFixture
{
    using BranchFoldFixture::BranchFoldFixture;

    struct Symbol
    {
        const char *name;
        bool foldable;
    };

    bool recognized( const std::string &name, bool internal = false )
    {
        const auto shape = extended_diamond( false );
        const auto callee = function( name );
        if ( internal )
        {
            const auto opaque = external( "opaque_reader" );
            emit( callee, 0, Opcode::CALL, "f", { opaque } );
            emit( callee, 0, Opcode::RET );
        }
        else
            program.function_ref( callee ).set_external( true );

        program.function_ref( shape.main ).basic_block_ref( shape.join )
            .pop_back_instruction();
        emit( shape.main, shape.join, Opcode::CALL, "f", { callee } );
        emit( shape.main, shape.join, Opcode::BRANCH, "l", { 7 } );

        const Program inspected( program );
        exec::BranchFoldAnalysis analysis( inspected );

        return analysis.find( { shape.main, 0, 0 } ).has_value();
    }
};

} // namespace sala::sym::test
