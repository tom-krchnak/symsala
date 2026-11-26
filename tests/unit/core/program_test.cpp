#include "framework.hpp"
#include "fixture/program.hpp"

#include <type_traits>


namespace sala::sym::test
{

static_assert( std::is_constructible_v< Program, sala::Program && > );
static_assert( std::is_same_v< decltype( std::declval< Program >().entry() ),
    const sala::Function & > );

SYMSALA_TEST( program )
{
    static constexpr std::array descriptors =
    {
        Descriptor::LOCAL, Descriptor::PARAMETER, Descriptor::STATIC,
        Descriptor::CONSTANT, Descriptor::FUNCTION
    };

    subtest( "assertions_have_a_distinct_core_error_type", []
    {
        ASSERT( true );
        int evaluations = 0;
        ASSERT( ++evaluations == 1 );
        SYMSALA_CHECK_EQUAL( evaluations, 1 );
        SYMSALA_CHECK_THROWS_AS( [] { ASSERT( false ); }(), exc::Assert );
        SYMSALA_CHECK_THROWS_AS( [] { ASSERT( false, "broken invariant" ); }(), exc::Error );

        try
        {
            ASSERT( false, "broken invariant ", 42 );
        }
        catch ( const exc::Assert &error )
        {
            const std::string message = error.what();
            SYMSALA_CHECK( message.find( __FILE__ ) != std::string::npos );
            SYMSALA_CHECK( message.find( "assert: broken invariant 42" ) != std::string::npos );
        }
    } );

    subtest( "unreachable_reports_an_assertion_at_the_call_site", []
    {
        SYMSALA_CHECK_THROWS_AS( [] { UNREACHABLE(); }(), exc::Assert );
        try
        {
            UNREACHABLE( "invalid state ", 42 );
        }
        catch ( const exc::Assert &error )
        {
            const std::string message = error.what();
            SYMSALA_CHECK( message.find( __FILE__ ) != std::string::npos );
            SYMSALA_CHECK( message.find( "unreachable: invalid state 42" ) != std::string::npos );
        }
    } );

    subtest( "program_owns_its_source_and_copies_are_independent", []
    {
        const auto build = []
        {
            ProgramFixture f;
            f.program.set_entry_function( f.function() );
            return Program( std::move( f.program ) );
        };
        const auto program = build();
        const auto copy = program;
        SYMSALA_CHECK_EQUAL( program.entry().name(), "main" );
        SYMSALA_CHECK_EQUAL( copy.entry().name(), "main" );
        SYMSALA_CHECK( &copy.entry() != &program.entry() );

        ProgramFixture f;
        f.program.set_entry_function( f.function() );
        const Program owned( f.program );
        f.program.function_ref( f.program.entry_function() ).set_name( "changed" );
        SYMSALA_CHECK_EQUAL( owned.entry().name(), "main" );
    } );

    subtest( "initializer_is_always_the_reserved_first_function", []
    {
        ProgramFixture f;
        f.function( "helper" );
        const auto main = f.function();
        f.program.set_entry_function( main );
        const Program program( std::move( f.program ) );

        SYMSALA_CHECK_EQUAL( program.entry_index(), main );
        SYMSALA_CHECK_EQUAL( program.initial_index(), 0u );
        SYMSALA_CHECK( program.is_initializer( 0 ) );
        SYMSALA_CHECK( !program.is_initializer( main ) );
        SYMSALA_CHECK( !program.is_initializer( 99 ) );
        SYMSALA_CHECK_EQUAL( program.initializer().name(),
            sala::Program::static_initializer_name() );
        SYMSALA_CHECK( &program.initializer() == &program.function( 0 ) );
        SYMSALA_CHECK_EQUAL( program.entry().name(), "main" );
    } );

    subtest( "nested_lookup_returns_native_read_only_objects", []
    {
        ProgramFixture f;
        const auto main = f.function();
        f.program.function_ref( main ).push_back_basic_block()
            .push_back_instruction().set_opcode( Opcode::RET );
        const Program program( std::move( f.program ) );

        const auto &function = program.function( main );
        const auto &block = function.basic_blocks()[ 1 ];
        const auto &instr = block.instructions()[ 0 ];
        const ProgramLocation loc{ .func = main, .block = 1, .instr = 0 };
        SYMSALA_CHECK( &program.block( loc ) == &block );
        SYMSALA_CHECK( &program.instr( loc ) == &instr );
    } );

    subtest( "invalid_navigation_is_checked", []
    {
        ProgramFixture f;
        const auto main = f.function();
        f.program.set_entry_function( 9 );
        const Program program( std::move( f.program ) );

        SYMSALA_CHECK_THROWS_AS( program.function( 9 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( program.block( 9, 0 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( program.block( main, 9 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( program.instr( { 9, 0, 0 } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( program.instr( { main, 9, 0 } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( program.instr( { main, 0, 0 } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( program.entry(), exc::Error );
    } );

    subtest( "constants_and_statics_are_owned_collections", []
    {
        ProgramFixture f;
        f.program.push_back_constant().push_back_byte( 42 );
        f.program.push_back_static_variable().set_num_bytes( 8 );
        const Program program( std::move( f.program ) );

        SYMSALA_CHECK_EQUAL( program.constants()[ 0 ].bytes()[ 0 ], 42u );
        SYMSALA_CHECK_EQUAL( program.statics()[ 0 ].num_bytes(), 8u );
    } );

    subtest( "operand_size_handles_each_storage_descriptor", []
    {
        ProgramFixture f;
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

        SYMSALA_CHECK_EQUAL( program.operand_size( main, instr, 0 ), 7u );
        SYMSALA_CHECK_EQUAL( program.operand_size( main, instr, 1 ), 5u );
        SYMSALA_CHECK_EQUAL( program.operand_size( main, instr, 2 ), 16u );
        SYMSALA_CHECK_EQUAL( program.operand_size( main, instr, 3 ), 3u );
        SYMSALA_CHECK_THROWS_AS( program.operand_size( main, instr, 4 ), exc::Unsupported );
    } );

    subtest( "operand_size_rejects_missing_operands_and_storage", []
    {
        ProgramFixture f;
        const auto main = f.function();
        auto &instruction = f.program.function_ref( main )
            .basic_block_ref( 0 ).push_back_instruction();
        for ( const auto descriptor : descriptors )
            instruction.push_back_operand( 9, descriptor );

        const Program program( std::move( f.program ) );
        const auto &instr = program.instr( { main, 0, 0 } );

        for ( u32 operand = 0; operand < 4; ++operand )
        {
            SYMSALA_CHECK_THROWS_AS( program.operand_size(
                main, instr, operand ), std::out_of_range );
        }
        SYMSALA_CHECK_THROWS_AS( program.operand_size( main, instr, 4 ), exc::Unsupported );
        SYMSALA_CHECK_THROWS_AS( program.operand_size( main, instr, 5 ), std::out_of_range );
        SYMSALA_CHECK_THROWS_AS( program.operand_size( 9, instr, 0 ), exc::Error );
    } );
}

} // namespace sala::sym::test
