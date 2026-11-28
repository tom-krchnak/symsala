#pragma once

#include "exec/fixture/external.hpp"
#include "fixture/directory.hpp"
#include "fixture/input.hpp"


namespace sala::sym::test
{

struct NondetFixture : ExternalFixture
{
    using ExternalFixture::ExternalFixture;

    void generation( std::string target = "reach_error" )
    {
        cover_error_call( std::move( target ) );
        config.output.enabled = true;
        config.output.generate_tests = true;
        config.output.data_bits = config.layout.ptr_bits;
        config.output.directory = files.path / "run";
        config.output.source = files.path / "source.c";
        std::ofstream source( config.output.source );
        source << "int main(void) { return 0; }\n";
        SYMSALA_CHECK( source.good() );
    }

    u32 input_function( const InputCase &entry )
    {
        return external( std::string( "__VERIFIER_nondet_" ) + entry.suffix,
            { pointer_bytes() } );
    }

    u32 wide_constant( u64 low, u64 high )
    {
        const auto index = static_cast< u32 >( program.constants().size() );
        auto &value = program.push_back_constant();
        for ( const auto limb : { low, high } )
        {
            for ( u32 i = 0; i < 8; ++i )
                value.push_back_byte( static_cast< u8 >( limb >> ( 8 * i ) ) );
        }
        return index;
    }

    u32 equal_branch( u32 function, u32 source, u32 value, u32 literal )
    {
        auto &f = program.function_ref( function );
        const auto condition = static_cast< u32 >( f.local_variables().size() );
        f.push_back_local_variable().set_num_bytes( 1 );
        const auto bad = block( function );
        const auto good = block( function );
        emit( function, source, Opcode::EQUAL, "llc",
            { condition, value, literal }, "u" );
        emit( function, source, Opcode::BRANCH, "l", { condition } );
        auto &branch = f.basic_block_ref( source );
        branch.push_back_successor( bad );
        branch.push_back_successor( good );
        emit( function, bad, Opcode::RET );
        return good;
    }

    const GeneratedTest &check_test() const
    {
        const auto &generated = executor->analysis().generation();
        SYMSALA_CHECK( generated.requested );
        SYMSALA_CHECK( !generated.failure );
        SYMSALA_CHECK_EQUAL( {
            .actual = generated.tests.size(),
            .expected = 1u,
        } );
        return generated.tests[ 0 ];
    }

    const exec::State &covered_state() const
    {
        const auto &hit = executor->analysis().coverage_hit();
        SYMSALA_CHECK( hit );
        return state( hit->state );
    }

    TemporaryDirectory files;
};

} // namespace sala::sym::test
