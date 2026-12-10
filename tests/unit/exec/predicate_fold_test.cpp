#include "exec/fixture/predicate_fold.hpp"
#include "exec/branch/fold_checks.hpp"
#include "fixture/combinations.hpp"

#include <algorithm>
#include <array>

namespace sala::sym::test
{
namespace
{

using Kind = PredicateFoldFixture::Kind;
using Shape = PredicateFoldFixture::Shape;

u64 completed_depth( const PredicateFoldFixture &f )
{
    u64 depth = 0;
    for ( u64 i = 0; i < f.executor->num_states(); ++i )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state( i ).status(),
            .expected = exec::State::Status::Completed,
        } );

        depth = std::max( depth, f.state( i ).depth );
    }

    return depth;
}

std::array< u64, 2 > outcomes( const PredicateFoldFixture &f,
    mem::FaultKind fault )
{
    std::array< u64, 2 > counts{};
    for ( u64 i = 0; i < f.executor->num_states(); ++i )
    {
        const auto &state = f.state( i );
        if ( state.status() == exec::State::Status::Completed )
            ++counts[ 0 ];
        else
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Error,
            } );
            SYMSALA_CHECK( state.terminal );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.terminal->error.fault().kind,
                .expected = fault,
            } );
            ++counts[ 1 ];
        }
    }

    return counts;
}

} // namespace

SYMSALA_TEST( enumeration_folding_preserves_alternatives_and_longest_path_cost )
{
    const std::array counts = { 2u, 3u, 8u };
    for_subtests( combinations( pointer_widths, counts ),
        [ & ]( u32 bits, u32 count )
    {
        PredicateFoldFixture ordinary( bits ), folded( bits );
        ordinary.config.fold_branches = false;
        ordinary.enumeration( Kind::Normal, count );

        const auto shape = folded.enumeration( Kind::Normal, count );
        Program inspected( folded.program );
        exec::EnumFoldAnalysis analysis( inspected );
        const auto recognized = analysis.find( folded.branch( shape ) );

        SYMSALA_CHECK( recognized );
        SYMSALA_CHECK_EQUAL( {
            .actual = recognized->constants.size(),
            .expected = count,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK( folded.executor->num_states() < ordinary.executor->num_states() );
        SYMSALA_CHECK_EQUAL( {
            .actual = completed_depth( folded ),
            .expected = completed_depth( ordinary ),
        } );
    } );
}

SYMSALA_TEST( enumeration_retains_a_later_accepted_value_for_the_caller )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        for ( bool fold : { false, true } )
        {
            PredicateFoldFixture f( bits );
            f.config.fold_branches = fold;
            const auto shape = f.enumeration();
            f.cover_error_call();

            const auto target = f.function( "reach_error" );
            f.emit( target, 0, Opcode::RET );
            f.program.function_ref( shape.main )
                .basic_block_ref( shape.good )
                .pop_back_instruction();

            const auto selected = f.expect_equal( shape.main,
                shape.good, { 4, Descriptor::LOCAL }, 15, 1 );
            f.emit( shape.main, selected, Opcode::CALL, "f", { target } );
            f.emit( shape.main, selected, Opcode::RET );

            auto &bad = f.program.function_ref( shape.main ).basic_block_ref( selected + 1 );
            bad.pop_back_instruction();
            f.emit( shape.main, selected + 1, Opcode::RET );

            SYMSALA_CHECK_EQUAL( {
                .actual = f.run(),
                .expected = exec::RunResult::Covered,
            } );
        }
    } );
}

SYMSALA_TEST( boolean_tail_folding_handles_noncanonical_truth_and_local_byte_reads )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        PredicateFoldFixture ordinary( bits ), folded( bits );
        ordinary.config.fold_branches = false;
        ordinary.boolean_tail();

        const auto shape = folded.boolean_tail();
        Program inspected( folded.program );
        exec::BoolTailAnalysis analysis( inspected );

        SYMSALA_CHECK( analysis.find( folded.branch( shape ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );

        SYMSALA_CHECK( folded.executor->num_states()
            < ordinary.executor->num_states() );
        SYMSALA_CHECK_EQUAL( {
            .actual = completed_depth( folded ),
            .expected = completed_depth( ordinary ),
        } );

        const auto states = folded.executor->num_states();
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.executor->num_states(),
            .expected = states,
        } );
    } );
}

SYMSALA_TEST( pure_return_folding_composes_integer_predicates_and_private_stores )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        PredicateFoldFixture ordinary( bits ), folded( bits );
        ordinary.config.fold_branches = false;
        ordinary.pure_return();

        const auto shape = folded.pure_return();
        Program inspected( folded.program );
        exec::PureReturnAnalysis analysis( inspected );

        SYMSALA_CHECK( analysis.find( folded.branch( shape ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK( folded.executor->num_states()
            < ordinary.executor->num_states() );
        SYMSALA_CHECK_EQUAL( {
            .actual = completed_depth( folded ),
            .expected = completed_depth( ordinary ),
        } );
    } );
}

SYMSALA_TEST( return_folds_preserve_short_circuit_memory_faults )
{
    const std::array kinds = { Kind::Uninitialized, Kind::InvalidRead };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, Kind kind )
    {
        for ( bool pure : { false, true } )
        {
            PredicateFoldFixture ordinary( bits ), folded( bits );
            ordinary.config.fold_branches = false;
            if ( pure )
            {
                ordinary.pure_return( kind );
                folded.pure_return( kind );
            }
            else
            {
                ordinary.boolean_tail( kind );
                folded.boolean_tail( kind );
            }

            SYMSALA_CHECK_EQUAL( {
                .actual = ordinary.run(),
                .expected = exec::RunResult::Exhausted,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = folded.run(),
                .expected = exec::RunResult::Exhausted,
            } );

            const auto fault = kind == Kind::Uninitialized
                ? mem::FaultKind::Uninitialized
                : mem::FaultKind::InvalidAccess;
            const auto expected = outcomes( ordinary, fault );
            const auto actual = outcomes( folded, fault );

            SYMSALA_CHECK_EQUAL( {
                .actual = actual[ 0 ],
                .expected = expected[ 0 ],
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = actual[ 1 ],
                .expected = expected[ 1 ],
            } );
            SYMSALA_CHECK( actual[ 0 ] && actual[ 1 ] );
        }
    } );
}

SYMSALA_TEST( enumeration_folding_preserves_a_fault_in_a_later_read )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        PredicateFoldFixture ordinary( bits ), folded( bits );
        ordinary.config.fold_branches = false;
        ordinary.enumeration( Kind::InvalidRead );
        folded.enumeration( Kind::InvalidRead );

        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );

        const auto expected = outcomes( ordinary, mem::FaultKind::InvalidAccess );
        const auto actual = outcomes( folded, mem::FaultKind::InvalidAccess );

        SYMSALA_CHECK_EQUAL( {
            .actual = actual[ 0 ],
            .expected = expected[ 0 ],
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual[ 1 ],
            .expected = expected[ 1 ],
        } );
        SYMSALA_CHECK( actual[ 0 ] && actual[ 1 ] );
    } );
}

SYMSALA_TEST( pure_return_folding_rejects_partially_defined_join_values )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        PredicateFoldFixture ordinary( bits ), folded( bits );
        ordinary.config.fold_branches = false;

        for ( auto *f : { &ordinary, &folded } )
        {
            const auto shape = f->pure_return();
            auto &tail = f->program.function_ref( shape.function ).basic_block_ref( 3 );
            tail.pop_back_instruction();
            tail.pop_back_instruction();
            f->emit( shape.function, 3, Opcode::JUMP );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );

        const auto expected = outcomes( ordinary, mem::FaultKind::Uninitialized );
        const auto actual = outcomes( folded, mem::FaultKind::Uninitialized );

        SYMSALA_CHECK_EQUAL( {
            .actual = actual[ 0 ],
            .expected = expected[ 0 ],
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = actual[ 1 ],
            .expected = expected[ 1 ],
        } );
        SYMSALA_CHECK( actual[ 0 ] && actual[ 1 ] );
    } );
}

SYMSALA_TEST( pure_return_folding_rejects_cycles_and_floating_point )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        for ( bool cycle : { false, true } )
        {
            PredicateFoldFixture f( bits );
            const auto shape = f.pure_return();
            auto &body = f.program.function_ref( shape.function )
                .basic_block_ref( shape.first_body );

            if ( cycle )
                body.successor_ref( 0 ) = shape.first_body;
            else
            {
                for ( u32 i = 0; i < body.instructions().size(); ++i )
                {
                    if ( body.instructions()[ i ].opcode() == Opcode::SHL )
                    {
                        body.instruction_ref( i ).set_opcode( Opcode::ADD );
                        body.instruction_ref( i ).set_modifier( Modifier::FLOATING );
                    }
                }
            }

            Program inspected( f.program );
            exec::PureReturnAnalysis analysis( inspected );

            SYMSALA_CHECK( !analysis.find( f.branch( shape ) ) );
        }
    } );
}

SYMSALA_TEST( pure_return_folding_falls_back_on_partial_load_store_aliases )
{
    for_subtests( combinations( pointer_widths ),
        [ & ]( u32 bits )
    {
        PredicateFoldFixture ordinary( bits ), folded( bits );
        ordinary.config.fold_branches = false;
        ordinary.pure_return( Kind::Alias );

        const auto shape = folded.pure_return( Kind::Alias );
        Program inspected( folded.program );
        exec::PureReturnAnalysis analysis( inspected );

        SYMSALA_CHECK( analysis.find( folded.branch( shape ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = ordinary.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.run(),
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = folded.executor->num_states(),
            .expected = ordinary.executor->num_states(),
        } );

        completed_depth( folded );
    } );
}

SYMSALA_TEST( return_folds_reject_effects_and_unsupported_arithmetic )
{
    constexpr std::array kinds = { Kind::Effect, Kind::Division };

    for_subtests( combinations( pointer_widths, kinds ),
        [ & ]( u32 bits, Kind kind )
    {
        PredicateFoldFixture f( bits );
        const auto shape = f.pure_return( kind );
        Program inspected( f.program );
        exec::PureReturnAnalysis analysis( inspected );

        SYMSALA_CHECK( !analysis.find( f.branch( shape ) ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.run(),
            .expected = exec::RunResult::Exhausted,
        } );

        completed_depth( f );
    } );
}

SYMSALA_TEST( return_fold_analyses_reject_valid_nonterminal_locations )
{
    for_subtests( combinations( pointer_widths ),
        []( u32 bits )
    {
        PredicateFoldFixture f( bits );
        const auto boolean = f.boolean_tail();
        const auto enumeration = f.enumeration();
        const auto pure = f.pure_return();

        Program inspected( f.program );
        exec::BoolTailAnalysis booleans( inspected );
        exec::EnumFoldAnalysis enumerations( inspected );
        exec::PureReturnAnalysis returns( inspected );

        SYMSALA_CHECK( !booleans.find( { boolean.function, 0, 0 } ) );
        SYMSALA_CHECK( !enumerations.find( { enumeration.function, 0, 0 } ) );
        SYMSALA_CHECK( !returns.find( { pure.function, 0, 0 } ) );

        SYMSALA_CHECK( booleans.find( f.branch( boolean ) ) );
        SYMSALA_CHECK( enumerations.find( f.branch( enumeration ) ) );
        SYMSALA_CHECK( returns.find( f.branch( pure ) ) );
    } );
}

SYMSALA_TEST( fold_checks_match_exact_instruction_shapes )
{
    PredicateFoldFixture f;
    const auto function = f.function();
    auto instr = f.emit( function, 0, Opcode::COPY, "lc", { 0, 0 } );

    using namespace exec::fold;
    SYMSALA_CHECK( has_arity( instr, 2 ) );
    SYMSALA_CHECK( !has_arity( instr, 1 ) );
    SYMSALA_CHECK( has_descriptors( instr,
        { Descriptor::LOCAL, Descriptor::CONSTANT } ) );
    SYMSALA_CHECK( !has_descriptors( instr, { Descriptor::LOCAL } ) );
    SYMSALA_CHECK( !has_descriptors( instr,
        { Descriptor::CONSTANT, Descriptor::LOCAL } ) );
    SYMSALA_CHECK( matches( instr, Opcode::COPY, Modifier::NONE,
        { Descriptor::LOCAL, Descriptor::CONSTANT } ) );
    SYMSALA_CHECK( !matches( instr, Opcode::LOAD, Modifier::NONE,
        { Descriptor::LOCAL, Descriptor::CONSTANT } ) );
    SYMSALA_CHECK( !matches( instr, Opcode::COPY, Modifier::SIGNED,
        { Descriptor::LOCAL, Descriptor::CONSTANT } ) );

}

SYMSALA_TEST( fold_checks_validate_scalar_resizing )
{
    struct Case
    {
        Opcode opcode;
        Modifier modifier;
        u64 destination, source;
        bool expected;
    };

    const std::array< Case, 20 > cases = { {
        { Opcode::COPY, Modifier::NONE, 1, 1, true },
        { Opcode::COPY, Modifier::NONE, 8, 8, true },
        { Opcode::COPY, Modifier::SIGNED, 1, 1, false },
        { Opcode::COPY, Modifier::NONE, 4, 1, false },
        { Opcode::COPY, Modifier::NONE, 0, 0, false },
        { Opcode::COPY, Modifier::NONE, 9, 9, false },
        { Opcode::EXTEND, Modifier::SIGNED, 8, 1, true },
        { Opcode::EXTEND, Modifier::UNSIGNED, 4, 1, true },
        { Opcode::EXTEND, Modifier::NONE, 4, 1, false },
        { Opcode::EXTEND, Modifier::FLOATING, 4, 1, false },
        { Opcode::EXTEND, Modifier::SIGNED, 1, 1, false },
        { Opcode::EXTEND, Modifier::UNSIGNED, 1, 4, false },
        { Opcode::EXTEND, Modifier::UNSIGNED, 1, 0, false },
        { Opcode::TRUNCATE, Modifier::SIGNED, 1, 8, true },
        { Opcode::TRUNCATE, Modifier::UNSIGNED, 1, 4, true },
        { Opcode::TRUNCATE, Modifier::NONE, 1, 4, false },
        { Opcode::TRUNCATE, Modifier::FLOATING_UNORDERED, 1, 4, false },
        { Opcode::TRUNCATE, Modifier::SIGNED, 4, 4, false },
        { Opcode::TRUNCATE, Modifier::UNSIGNED, 8, 1, false },
        { Opcode::LOAD, Modifier::NONE, 1, 1, false },
    } };

    for_subtests( combinations( cases ),
        [ ]( const Case &test )
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = exec::fold::valid_resize( test.opcode,
                test.modifier, test.destination, test.source ),
            .expected = test.expected,
        } );
    } );
}

SYMSALA_TEST( fold_checks_validate_scalar_operand_kinds_and_widths )
{
    for_subtests( combinations( pointer_widths ),
        [ ]( u32 bits )
    {
        PredicateFoldFixture f( bits );
        const auto function = f.function( "checks", { 0, 1, 8, 9 },
            { f.pointer_bytes(), 0, 9 } );
        const auto empty = f.constant( 0, 0 ), byte = f.constant( 0, 1 );
        const auto wide = f.constant( 0, 8 );
        const auto oversized = static_cast< u32 >( f.program.constants().size() );

        auto &constant = f.program.push_back_constant();
        for ( u32 i = 0; i < 9; ++i )
            constant.push_back_byte( 0 );

        struct Case
        {
            const char *descriptors;
            u32 id;
            bool expected;
        };

        const std::array cases = {
            Case{ "ll", 0, false },
            Case{ "ll", 1, true },
            Case{ "ll", 2, true },
            Case{ "ll", 3, false },
            Case{ "lp", 0, true },
            Case{ "lp", 1, false },
            Case{ "lp", 2, false },
            Case{ "lc", empty, false },
            Case{ "lc", byte, true },
            Case{ "lc", wide, true },
            Case{ "lc", oversized, false },
            Case{ "ls", f.global( 1 ), false },
            Case{ "lf", function, false },
        };

        for ( const auto &test : cases )
            f.emit( function, 0, Opcode::COPY, test.descriptors, { 1, test.id } );

        Program inspected( f.program );
        const exec::fold::Checks checks( inspected, function );
        const auto &instructions = inspected.block( function, 0 ).instructions();

        for ( u32 i = 0; i < cases.size(); ++i )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = checks.scalar_operand( instructions[ i ], 1 ),
                .expected = cases[ i ].expected,
            } );
        }
    } );
}

SYMSALA_TEST( fold_checks_require_a_unique_direct_local_address_definition )
{
    const std::array sizes = { 0u, 1u, 8u, 9u };
    const std::array definitions = { 0u, 1u, 2u };

    for_subtests( combinations( pointer_widths, sizes, definitions ),
        []( u32 bits, u32 bytes, u32 count )
    {
        PredicateFoldFixture f( bits );
        const auto function = f.function( "address", { f.pointer_bytes(), bytes } );
        for ( u32 i = 0; i < count; ++i )
            f.emit( function, 0, Opcode::ADDRESS, "ll", { 0, 1 } );

        f.emit( function, 0, Opcode::STORE, "lc", { 0, f.constant( 0, 1 ) } );
        Program inspected( f.program );
        const exec::fold::Checks checks( inspected, function );

        SYMSALA_CHECK_EQUAL( {
            .actual = bool( checks.addressed_local( 0 ) ),
            .expected = count == 1 && bytes > 0 && bytes <= 8,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = bool( checks.addressed_local( 0, 1 ) ),
            .expected = count == 1 && bytes == 1,
        } );
    } );
}

SYMSALA_TEST( fold_checks_validate_the_entire_byte_return_suffix )
{
    const std::array variants = { 0u, 1u, 2u, 3u, 4u, 5u, 8u };

    for_subtests( combinations( pointer_widths, variants ),
        [ ]( u32 bits, u32 variant )
    {
        PredicateFoldFixture f( bits );
        const auto function = f.return_suffix();

        Program inspected( f.program );
        const exec::fold::Checks checks( inspected, function );
        auto block = inspected.block( function, 0 );

        switch ( variant )
        {
            case 1:
                block.instruction_ref( 0 ).set_modifier( Modifier::FLOATING );
                break;
            case 2:
                block.instruction_ref( 1 ).set_modifier( Modifier::SIGNED );
                break;
            case 3:
                block.instruction_ref( 1 ).set_opcode( Opcode::EXTEND );
                break;
            case 4:
                block.instruction_ref( 3 ).set_opcode( Opcode::EXTEND );
                break;
            case 5:
                block.instruction_ref( 4 ).set_modifier( Modifier::SIGNED );
                break;
            case 8:
                block.instruction_ref( 1 ).assign(
                    f.emit( function, 0, Opcode::COPY, "ll", { 2, 2 } ) );
                break;
        }

        const auto returned = checks.returned_byte( block );
        SYMSALA_CHECK_EQUAL( {
            .actual = bool( returned ),
            .expected = variant == 0,
        } );

        if ( returned )
        {
            SYMSALA_CHECK_EQUAL( {
                .actual = *returned,
                .expected = 0u,
            } );
        }
    } );
}

SYMSALA_TEST( fold_checks_validate_branch_and_jump_terminators )
{
    for_subtests( combinations( pointer_widths ),
        [ ]( u32 bits )
    {
        PredicateFoldFixture f( bits );
        const auto function = f.function( "terminators", { 1, 4 } );
        const auto jump = f.block( function ), wide = f.block( function );

        f.emit( function, 0, Opcode::BRANCH, "l", { 0 } );
        f.successors( function, 0, { jump, wide } );
        f.emit( function, jump, Opcode::JUMP );
        f.successors( function, jump, { 0 } );
        f.emit( function, wide, Opcode::BRANCH, "l", { 1 } );
        f.successors( function, wide, { 0, jump } );

        const auto returned = f.block( function );
        f.emit( function, returned, Opcode::RET );
        Program inspected( f.program );
        const exec::fold::Checks checks( inspected, function );

        const auto get_block = [ & ]( u32 i )
            { return inspected.block( function, i ); };
        SYMSALA_CHECK(  checks.terminator( get_block( 0 ) ) );
        SYMSALA_CHECK(  checks.terminator( get_block( jump ) ) );
        SYMSALA_CHECK( !checks.terminator( get_block( wide ) ) );
        SYMSALA_CHECK( !checks.terminator( get_block( returned ) ) );
    } );
}

} // namespace sala::sym::test
