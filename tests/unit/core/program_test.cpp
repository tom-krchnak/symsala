#include "framework.hpp"
#include "fixture/program.hpp"

#include <type_traits>


namespace sala::sym::test
{

static_assert( !std::is_constructible_v< ProgramView, Program && > );
static_assert( !std::is_constructible_v< ProgramView, const Program && > );
static_assert( std::is_same_v< decltype( std::declval< ProgramView >().entry() ),
    const sala::Function & > );

SYMSALA_TEST( program_view )
{
    static constexpr std::array descriptors =
    {
        Descriptor::LOCAL, Descriptor::PARAMETER, Descriptor::STATIC,
        Descriptor::CONSTANT, Descriptor::FUNCTION
    };

    subtest( "empty_program_has_no_initializer_or_entry", []
    {
        ProgramFixture f;

        SYMSALA_CHECK( !f.view.has_initializer() );
        SYMSALA_CHECK( !f.view.is_initializer( 0 ) );
        SYMSALA_CHECK_EQUAL( f.view.entry_index(), 0u );
        SYMSALA_CHECK( f.view.constants().empty() );
        SYMSALA_CHECK( f.view.statics().empty() );
        SYMSALA_CHECK_THROWS_AS( f.view.entry(), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.view.initializer(), exc::Error );
    } );

    subtest( "entry_lookup_uses_the_selected_index", []
    {
        ProgramFixture f;
        f.function( "helper" );
        const auto main = f.function();
        f.program.set_entry_function( main );

        SYMSALA_CHECK_EQUAL( f.view.entry_index(), main );
        SYMSALA_CHECK_EQUAL( f.view.initial_index(), main );
        SYMSALA_CHECK( &f.view.entry() == &f.program.functions()[ main ] );
        SYMSALA_CHECK( !f.view.has_initializer() );
        SYMSALA_CHECK( !f.view.is_initializer( 0 ) );
    } );

    subtest( "initializer_is_detected_by_its_reserved_index_and_name", []
    {
        ProgramFixture f;
        const auto init = f.function( Program::static_initializer_name() );
        const auto main = f.function();
        f.program.set_entry_function( main );

        SYMSALA_CHECK( f.view.has_initializer() );
        SYMSALA_CHECK( f.view.is_initializer( init ) );
        SYMSALA_CHECK( !f.view.is_initializer( main ) );
        SYMSALA_CHECK( !f.view.is_initializer( 99 ) );
        SYMSALA_CHECK_EQUAL( f.view.initial_index(), init );
        SYMSALA_CHECK( &f.view.initializer() == &f.program.functions()[ init ] );
        SYMSALA_CHECK( &f.view.entry() == &f.program.functions()[ main ] );
    } );

    subtest( "initializer_name_at_another_index_is_not_special", []
    {
        ProgramFixture f;
        f.function( "helper" );
        f.function( Program::static_initializer_name() );
        const auto main = f.function();
        f.program.set_entry_function( main );

        SYMSALA_CHECK( !f.view.has_initializer() );
        SYMSALA_CHECK_EQUAL( f.view.initial_index(), main );
        SYMSALA_CHECK_THROWS_AS( f.view.initializer(), exc::Error );
    } );

    subtest( "initializer_selected_as_entry_is_not_a_separate_startup_phase", []
    {
        ProgramFixture f;
        const auto init = f.function( Program::static_initializer_name() );
        f.program.set_entry_function( init );

        SYMSALA_CHECK( !f.view.has_initializer() );
        SYMSALA_CHECK( !f.view.is_initializer( init ) );
        SYMSALA_CHECK_EQUAL( f.view.initial_index(), init );
        SYMSALA_CHECK( &f.view.entry() == &f.program.functions()[ init ] );
        SYMSALA_CHECK_THROWS_AS( f.view.initializer(), exc::Error );
    } );

    subtest( "views_do_not_cache_initializer_or_entry_metadata", []
    {
        ProgramFixture f;
        const auto init = f.function( Program::static_initializer_name() );
        const auto main = f.function();
        const auto copy = f.view;

        f.program.set_entry_function( main );
        SYMSALA_CHECK( f.view.has_initializer() );
        SYMSALA_CHECK( copy.has_initializer() );

        f.program.set_entry_function( init );
        SYMSALA_CHECK( !f.view.has_initializer() );
        SYMSALA_CHECK_EQUAL( copy.entry_index(), init );

        f.program.set_entry_function( main );
        f.program.function_ref( init ).set_name( "ordinary_function" );
        SYMSALA_CHECK( !f.view.has_initializer() );
        SYMSALA_CHECK( !copy.has_initializer() );
        SYMSALA_CHECK_EQUAL( copy.initial_index(), main );
    } );

    subtest( "nested_lookup_returns_native_read_only_objects", []
    {
        ProgramFixture f;
        const auto main = f.function();
        f.program.function_ref( main ).push_back_basic_block()
            .push_back_instruction().set_opcode( Opcode::RET );

        const auto &function = f.program.functions()[ main ];
        const auto &block = function.basic_blocks()[ 1 ];
        const auto &instr = block.instructions()[ 0 ];
        SYMSALA_CHECK( &f.view.function( main ) == &function );

        const ProgramLocation loc{ .func = main, .block = 1, .instr = 0 };
        SYMSALA_CHECK( &f.view.block( loc ) == &block );
        SYMSALA_CHECK( &f.view.instr( loc ) == &instr );
    } );

    subtest( "invalid_navigation_is_checked", []
    {
        ProgramFixture f;
        const auto main = f.function();

        SYMSALA_CHECK_THROWS_AS( f.view.function( 9 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.view.block( 9, 0 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.view.block( main, 9 ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.view.instr( { 9, 0, 0 } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.view.instr( { main, 9, 0 } ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.view.instr( { main, 0, 0 } ), exc::Error );

        f.program.set_entry_function( 9 );
        SYMSALA_CHECK_THROWS_AS( f.view.entry(), exc::Error );
    } );

    subtest( "constants_and_statics_are_borrowed_collections", []
    {
        ProgramFixture f;
        f.program.push_back_constant().push_back_byte( 42 );
        f.program.push_back_static_variable().set_num_bytes( 8 );

        SYMSALA_CHECK( &f.view.constants() == &f.program.constants() );
        SYMSALA_CHECK( &f.view.statics() == &f.program.static_variables() );
        SYMSALA_CHECK_EQUAL( f.view.constants()[ 0 ].bytes()[ 0 ], 42u );
        SYMSALA_CHECK_EQUAL( f.view.statics()[ 0 ].num_bytes(), 8u );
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

        auto &instr = f.program.function_ref( main )
            .basic_block_ref( 0 ).push_back_instruction();

        for ( const auto descriptor : descriptors )
            instr.push_back_operand( 0, descriptor );

        SYMSALA_CHECK_EQUAL( f.view.operand_size( main, instr, 0 ), 7u );
        SYMSALA_CHECK_EQUAL( f.view.operand_size( main, instr, 1 ), 5u );
        SYMSALA_CHECK_EQUAL( f.view.operand_size( main, instr, 2 ), 16u );
        SYMSALA_CHECK_EQUAL( f.view.operand_size( main, instr, 3 ), 3u );
        SYMSALA_CHECK_THROWS_AS( f.view.operand_size( main, instr, 4 ), exc::Unsupported );

        f.program.function_ref( main ).last_local_variable_ref().set_num_bytes( 32 );
        SYMSALA_CHECK_EQUAL( f.view.operand_size( main, instr, 0 ), 32u );
    } );

    subtest( "operand_size_rejects_missing_operands_and_storage", []
    {
        ProgramFixture f;
        const auto main = f.function();
        auto &instr = f.program.function_ref( main )
            .basic_block_ref( 0 ).push_back_instruction();

        for ( const auto descriptor : descriptors )
            instr.push_back_operand( 9, descriptor );

        for ( u32 operand = 0; operand < 4; ++operand )
        {
            SYMSALA_CHECK_THROWS_AS(
                f.view.operand_size( main, instr, operand ), std::out_of_range );
        }

        SYMSALA_CHECK_THROWS_AS( f.view.operand_size( main, instr, 4 ), exc::Unsupported );
        SYMSALA_CHECK_THROWS_AS( f.view.operand_size( main, instr, 5 ), std::out_of_range );
        SYMSALA_CHECK_THROWS_AS( f.view.operand_size( 9, instr, 0 ), exc::Error );
    } );
}

} // namespace sala::sym::test
