#include "framework.hpp"
#include "fixture/program_builder.hpp"
#include "utils/string.hpp"

#include <type_traits>

namespace sala::sym::test
{

static_assert( std::is_constructible_v< Program, sala::Program && > );
SYMSALA_CHECK_TYPE( const sala::Function &, std::declval< Program >().entry() );

SYMSALA_TEST( assertion_error_type )
{
    ASSERT( true );

    int evaluations = 0;
    ASSERT( ++evaluations == 1 );

    SYMSALA_CHECK_EQUAL( {
        .actual = evaluations,
        .expected = 1,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        [] { ASSERT( false ); }() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        [] { ASSERT( false, "broken invariant" ); }() );

    try
    {
        ASSERT( false, "broken invariant ", 42 );
    }
    catch ( const exc::Assert &error )
    {
        const std::string message = error.what();
        SYMSALA_CHECK( util::contains( message, __FILE__ ) );
        SYMSALA_CHECK( util::contains( message,
            "assert: broken invariant 42" ) );
    }
}

SYMSALA_TEST( unreachable_location )
{
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        [] { UNREACHABLE(); }() );
    try
    {
        UNREACHABLE( "invalid state ", 42 );
    }
    catch ( const exc::Assert &error )
    {
        const std::string message = error.what();
        SYMSALA_CHECK( util::contains( message, __FILE__ ) );
        SYMSALA_CHECK( util::contains( message,
            "unreachable: invalid state 42" ) );
    }
}

SYMSALA_TEST( source_ownership )
{
    const auto build = []
    {
        ProgramBuilder f;

        f.program.set_entry_function( f.function() );
        return Program( std::move( f.program ) );
    };
    const auto program = build();
    const auto copy = program;

    SYMSALA_CHECK_EQUAL( {
        .actual = program.entry().name(),
        .expected = "main",
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = copy.entry().name(),
        .expected = "main",
    } );
    SYMSALA_CHECK( &copy.entry() != &program.entry() );

    ProgramBuilder f;

    f.program.set_entry_function( f.function() );
    const Program owned( f.program );
    f.program.function_ref( f.program.entry_function() ).set_name( "changed" );

    SYMSALA_CHECK_EQUAL( {
        .actual = owned.entry().name(),
        .expected = "main",
    } );
}

SYMSALA_TEST( reserved_initializer )
{
    ProgramBuilder f;

    f.function( "helper" );
    const auto main = f.function();
    f.program.set_entry_function( main );
    const Program program( std::move( f.program ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = program.entry_index(),
        .expected = main,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.initial_index(),
        .expected = 0u,
    } );
    SYMSALA_CHECK( program.is_initializer( 0 ) );
    SYMSALA_CHECK( !program.is_initializer( main ) );
    SYMSALA_CHECK( !program.is_initializer( 99 ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.initializer().name(),
        .expected = sala::Program::static_initializer_name(),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &program.initializer(),
        .expected = &program.function( 0 ),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.entry().name(),
        .expected = "main",
    } );
}

SYMSALA_TEST( readonly_lookup )
{
    ProgramBuilder f;

    const auto main = f.function();
    f.program.function_ref( main ).push_back_basic_block()
        .push_back_instruction().set_opcode( Opcode::RET );
    const Program program( std::move( f.program ) );

    const auto &function = program.function( main );
    const auto &block = function.basic_blocks()[ 1 ];
    const auto &instr = block.instructions()[ 0 ];

    const ProgramLocation loc{ .func = main, .block = 1, .instr = 0 };

    SYMSALA_CHECK_EQUAL( {
        .actual = &program.block( loc ),
        .expected = &block,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = &program.instr( loc ),
        .expected = &instr,
    } );
}

SYMSALA_TEST( invalid_navigation )
{
    ProgramBuilder f;

    const auto main = f.function();
    f.program.set_entry_function( 9 );
    const Program program( std::move( f.program ) );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.function( 9 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.block( 9, 0 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.block( main, 9 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.instr( { 9, 0, 0 } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.instr( { main, 9, 0 } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.instr( { main, 0, 0 } ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.entry() );
}

SYMSALA_TEST( owned_collections )
{
    ProgramBuilder f;

    f.program.push_back_constant().push_back_byte( 42 );
    f.program.push_back_static_variable().set_num_bytes( 8 );
    const Program program( std::move( f.program ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = program.constants()[ 0 ].bytes()[ 0 ],
        .expected = 42u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.statics()[ 0 ].num_bytes(),
        .expected = 8u,
    } );
}

SYMSALA_TEST( operand_sizes )
{
    static constexpr std::array descriptors =
    {
        Descriptor::LOCAL, Descriptor::PARAMETER, Descriptor::STATIC,
        Descriptor::CONSTANT, Descriptor::FUNCTION
    };

    ProgramBuilder f;

    const auto main = f.function();
    f.program.function_ref( main ).push_back_local_variable().set_num_bytes( 7 );
    f.program.function_ref( main ).push_back_parameter().set_num_bytes( 5 );
    f.program.push_back_static_variable().set_num_bytes( 16 );
    auto &constant = f.program.push_back_constant();
    for ( u32 i = 0; i < 3; ++i )
        constant.push_back_byte( 0 );
    auto &instruction = f.program.function_ref( main )
        .basic_block_ref( 0 ).push_back_instruction();
    for ( const auto descriptor : descriptors )
        instruction.push_back_operand( 0, descriptor );
    const Program program( std::move( f.program ) );
    const auto &instr = program.instr( { main, 0, 0 } );

    SYMSALA_CHECK_EQUAL( {
        .actual = program.operand_size( main, instr, 0 ),
        .expected = 7u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.operand_size( main, instr, 1 ),
        .expected = 5u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.operand_size( main, instr, 2 ),
        .expected = 16u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = program.operand_size( main, instr, 3 ),
        .expected = 3u,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
        program.operand_size( main, instr, 4 ) );
}

SYMSALA_TEST( invalid_operands )
{
    static constexpr std::array descriptors =
    {
        Descriptor::LOCAL, Descriptor::PARAMETER, Descriptor::STATIC,
        Descriptor::CONSTANT, Descriptor::FUNCTION
    };

    ProgramBuilder f;

    const auto main = f.function();
    auto &instruction = f.program.function_ref( main )
        .basic_block_ref( 0 ).push_back_instruction();
    for ( const auto descriptor : descriptors )
        instruction.push_back_operand( 9, descriptor );

    const Program program( std::move( f.program ) );
    const auto &instr = program.instr( { main, 0, 0 } );

    for ( u32 operand = 0; operand < 4; ++operand )
    {
        SYMSALA_CHECK_THROWS_AS( std::out_of_range,
            program.operand_size(
                main, instr, operand ) );
    }
    SYMSALA_CHECK_THROWS_AS( exc::Unsupported,
        program.operand_size( main, instr, 4 ) );
    SYMSALA_CHECK_THROWS_AS( std::out_of_range,
        program.operand_size( main, instr, 5 ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        program.operand_size( 9, instr, 0 ) );
}

} // namespace sala::sym::test
