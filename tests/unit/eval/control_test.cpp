#include "framework.hpp"
#include "fixture/evaluator.hpp"
#include "utils.hpp"

#include <array>
#include <string>
#include <type_traits>
#include <utility>


namespace sala::sym::test
{

namespace Result = exec::eval;

static_assert( std::is_same_v<
    decltype( std::declval< const Result::Outcome & >().error() ),
    const Result::GuardedError & > );

SYMSALA_TEST( control )
{
    subtest( "outcome_error_accessors", []
    {
        EvaluatorFixture f;

        const Result::Outcome success{ f.state, Result::Advance{} };
        SYMSALA_CHECK( !success.is_error() );
        SYMSALA_CHECK_THROWS_AS( success.error(), exc::Error );

        const Result::Outcome failure{ f.state, Result::GuardedError{
            mem::InvalidAccess( "test fault" ), f.ctx.FALSE } };
        SYMSALA_CHECK( failure.is_error() );
        SYMSALA_CHECK( failure.error().guard.is_false() );
        SYMSALA_CHECK( &failure.error().guard.ctx() == &f.ctx );
    } );

    subtest( "evaluator_updates_borrowed_statistics", []
    {
        EvaluatorFixture f;
        f.add( Opcode::NOP );
        f.evaluator->step( *f.state );
        f.evaluator->step( *f.state );

        const u64 enabled = Statistics::enabled ? 1 : 0;
        SYMSALA_CHECK_EQUAL( f._stats.eval.instructions, 2 * enabled );
        SYMSALA_CHECK_EQUAL( f._stats.exec.states, enabled );
        SYMSALA_CHECK_EQUAL( f._stats.solver.queries, 0u );

        f._stats.eval = {};
        f.evaluator->step( *f.state );
        SYMSALA_CHECK_EQUAL( f._stats.eval.instructions, enabled );
        SYMSALA_CHECK_EQUAL( f._stats.exec.states, enabled );
    } );

    for ( const auto instr : { 0u, 1u } )
    {
        subtest( concat( "nop_pc_", instr ), [ = ]
        {
            EvaluatorFixture f;
            for ( u32 i = 0; i <= instr; ++i )
                f.add( Opcode::NOP );
            f.pc( 0, instr );

            const auto result = f.evaluator->step( *f.state );

            SYMSALA_CHECK( result_is< Result::Advance >( result ) );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.block, 0u );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, instr );
        } );
    }


    subtest( "jump_defers_transfer_to_successor", [ & ]
    {
        EvaluatorFixture f;
        const auto first = f.add_block();
        f.add( Opcode::JUMP );
        f.successors( 0, { first } );

        const auto result = f.evaluator->step( *f.state );
        const auto &jump = result_as< Result::Jump >( result );

        SYMSALA_CHECK_EQUAL( jump.block, first );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.block, 0u );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
    } );

    for ( const auto value : { u64( 0 ), u64( 1 ) } )
    {
        subtest( concat( "branch_boolean_", value ), [ = ]
        {
            EvaluatorFixture f{ { 1 } };
            const auto false_block = f.add_block();
            const auto true_block = f.add_block();
            f.set_local( 0, value );
            f.add( Opcode::BRANCH, { { 0, Descriptor::LOCAL } } );
            f.successors( 0, { false_block, true_block } );

            const auto result = f.evaluator->step( *f.state );
            const auto &branch = result_as< Result::Branch >( result );

            SYMSALA_CHECK_EQUAL( branch.false_block, false_block );
            SYMSALA_CHECK_EQUAL( branch.true_block, true_block );
            SYMSALA_CHECK_EQUAL( branch.condition.is_true(), value != 0 );
            SYMSALA_CHECK_EQUAL( branch.condition.is_false(), value == 0 );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.block, 0u );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );
    }
    subtest( "branch_preserves_symbolic_condition", [ & ]
    {
        EvaluatorFixture f{ { 1 } };
        const auto condition = f.ctx.fresh(
            "condition", f.ctx.bool_sort() );
        f.set_local( 0, ite( condition, f.value( 1, 8 ), f.value( 0, 8 ) ) );

        const auto false_block = f.add_block();
        const auto true_block = f.add_block();
        f.add( Opcode::BRANCH, { { 0, Descriptor::LOCAL } } );
        f.successors( 0, { false_block, true_block } );

        const auto result = f.evaluator->step( *f.state );
        const auto &branch = result_as< Result::Branch >( result );

        SYMSALA_CHECK( branch.condition.is_bool() );
        SYMSALA_CHECK_EXPR( f.solvers, branch.condition, condition );
        SYMSALA_CHECK_EQUAL( branch.false_block, false_block );
        SYMSALA_CHECK_EQUAL( branch.true_block, true_block );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
    } );


    subtest( "call_preserves_mixed_width_argument_order", [ & ]
    {
        constexpr u64 v0 = 0x11;
        constexpr u64 v1 = 0x2233;
        constexpr u64 v2 = 0x44556677;
        constexpr u64 v3 = 0x8899aabbccddeeffULL;

        EvaluatorFixture f{ { 1, 2, 4, 8 } };
        const auto callee = f.add_function( {}, { 8, 1, 4, 2 } );
        f.set_local( 0, v0 );
        f.set_local( 1, v1 );
        f.set_local( 2, v2 );
        f.set_local( 3, v3 );
        f.add( Opcode::CALL,
            {
                { callee, Descriptor::FUNCTION },
                { 3, Descriptor::LOCAL },
                { 0, Descriptor::LOCAL },
                { 2, Descriptor::LOCAL },
                { 1, Descriptor::LOCAL }
            } );

        const auto result = f.evaluator->step( *f.state );
        const auto &call = result_as< Result::Call >( result );

        const auto arg = [ & ]( u64 i ) { return call.args[ i ]; };
        const auto arg_size = [ & ]( u64 i )
            { return arg( i ).width(); };

        SYMSALA_CHECK_EQUAL( call.function, callee );
        SYMSALA_CHECK_EQUAL( call.args.size(), std::size_t( 4 ) );

        SYMSALA_CHECK_EQUAL( arg_size( 0 ), 64 );
        SYMSALA_CHECK_EQUAL( arg_size( 1 ), 8 );
        SYMSALA_CHECK_EQUAL( arg_size( 2 ), 32 );
        SYMSALA_CHECK_EQUAL( arg_size( 3 ), 16 );

        SYMSALA_CHECK_EXPR( f.solvers, arg( 0 ), f.value( v3, 64 ) );
        SYMSALA_CHECK_EXPR( f.solvers, arg( 1 ), f.value( v0, 8  ) );
        SYMSALA_CHECK_EXPR( f.solvers, arg( 2 ), f.value( v2, 32 ) );
        SYMSALA_CHECK_EXPR( f.solvers, arg( 3 ), f.value( v1, 16 ) );

        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        SYMSALA_CHECK_EQUAL( f.state->frames.size(), std::size_t( 1 ) );
    } );

    subtest( "call_with_symbolic_argument_preserves_expression", [ & ]
    {
        EvaluatorFixture f{ { 1 } };
        const auto callee = f.add_function( {}, { 1 } );
        const auto argument = f.ctx.fresh(
            "call_argument", f.ctx.bv_sort( 8 ) );
        f.set_local( 0, argument );
        f.add( Opcode::CALL,
            {
                { callee, Descriptor::FUNCTION },
                { 0, Descriptor::LOCAL }
            } );

        const auto result = f.evaluator->step( *f.state );
        const auto &call = result_as< Result::Call >( result );

        SYMSALA_CHECK_EQUAL( call.args.size(), std::size_t( 1 ) );
        SYMSALA_CHECK_EXPR( f.solvers, call.args[ 0 ], argument );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
    } );

    subtest( "call_with_no_arguments", [ & ]
    {
        EvaluatorFixture f;
        const auto callee = f.add_function();
        f.add( Opcode::CALL, { { callee, Descriptor::FUNCTION } } );

        const auto result = f.evaluator->step( *f.state );
        const auto &call = result_as< Result::Call >( result );

        SYMSALA_CHECK_EQUAL( call.function, callee );
        SYMSALA_CHECK( call.args.empty() );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
    } );

    constexpr std::array descriptors =
    {
        std::pair{ "local", Descriptor::LOCAL },
        std::pair{ "parameter", Descriptor::PARAMETER },
        std::pair{ "static", Descriptor::STATIC },
        std::pair{ "constant", Descriptor::CONSTANT },
    };
    for ( const auto &[ name, descriptor ] : descriptors )
    {
        subtest( concat( "call_argument_", name ), [ = ]
        {
            EvaluatorFixture f{ { 1 }, { { 0x44 } } };
            f.add_storage( descriptor, { 1 } );
            u64 expected = 0;

            if ( descriptor == Descriptor::LOCAL )
            {
                f.set_storage( descriptor, 0, 0x11 );
                expected = 0x11;
            }
            else if ( descriptor == Descriptor::PARAMETER )
            {
                f.set_storage( descriptor, 0, 0x22 );
                expected = 0x22;
            }
            else if ( descriptor == Descriptor::STATIC )
            {
                f.set_storage( descriptor, 0, 0x33 );
                expected = 0x33;
            }
            else
                expected = 0x44;

            const auto callee = f.add_function( {}, { 1 } );
            f.add( Opcode::CALL,
                {
                    { callee, Descriptor::FUNCTION },
                    { 0, descriptor }
                } );

            const auto result = f.evaluator->step( *f.state );
            const auto &call = result_as< Result::Call >( result );

            SYMSALA_CHECK_EQUAL( call.function, callee );
            SYMSALA_CHECK_EQUAL( call.args.size(), std::size_t( 1 ) );
            SYMSALA_CHECK_EXPR( f.solvers, call.args[ 0 ], f.value( expected, 8 ) );
            SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        } );
    }

    subtest( "return_result", [ & ]
    {
        EvaluatorFixture f;
        f.add( Opcode::RET );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< Result::Return >( result ) );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
        SYMSALA_CHECK_EQUAL( f.state->frames.size(), std::size_t( 1 ) );
    } );

    subtest( "halt_result", [ & ]
    {
        EvaluatorFixture f;
        f.add( Opcode::HALT );

        const auto result = f.evaluator->step( *f.state );

        SYMSALA_CHECK( result_is< Result::Halt >( result ) );
        SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 0u );
    } );

}

SYMSALA_TEST( branch_from_wide_comparison )
{
    for ( const auto bits : { 16u, 32u, 64u } )
    {
        const std::array< u64, 3 > values = { 0, 0x100, 1ull << ( bits - 1 ) };

        for ( const auto value : values )
        {
            subtest( concat( bits, "_value_", value ), [ = ]
            {
                EvaluatorFixture f{ { bits / 8, bits / 8, 1 } };
                f.set_local( 0, value );
                f.set_local( 1, 0 );
                f.add_binary( Opcode::UNEQUAL, 2, 0, 1, u_mod );

                const auto false_block = f.add_block();
                const auto true_block = f.add_block();
                f.add( Opcode::BRANCH, { { 2, Descriptor::LOCAL } } );
                f.successors( 0, { false_block, true_block } );

                const auto comparison = f.evaluate( 2 );
                const auto expected = f.value( value != 0, 8 );
                SYMSALA_CHECK_EXPR( f.solvers, comparison, expected );

                f.pc( 0, 1 );
                const auto result = f.evaluator->step( *f.state );
                const auto &branch = result_as< Result::Branch >( result );
                const auto condition = f.ctx.bool_val( value != 0 );

                SYMSALA_CHECK_EXPR( f.solvers, branch.condition, condition );
                SYMSALA_CHECK_EQUAL( branch.false_block, false_block );
                SYMSALA_CHECK_EQUAL( branch.true_block, true_block );
                SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 1u );
            } );
        }
    }
}

SYMSALA_TEST( active_frame_and_immediate_store )
{
    EvaluatorFixture f{ { 8, 8 } };
    f.add_parameter( 8 );
    f.add_parameter( 8 );
    f.set_local( 1, 0xabcdef );
    f.set_parameter( 1, 0x76543210 );
    for ( u32 i = 0; i < 3; ++i )
        f.add( Opcode::NOP );

    f.add( Opcode::HALT );

    const auto caller_block = f.add_block();
    f.add( Opcode::NOP, {}, no_mod, caller_block );
    f.add( Opcode::HALT, {}, no_mod, caller_block );
    f.pc( 0, 3 );

    const auto callee = f.add_function( { 1, 2 }, { 1, 2 } );
    f.enter( callee );

    const auto block = f.add_block();
    f.add( Opcode::HALT );
    f.add( Opcode::NOP, {}, no_mod, block );
    f.add( Opcode::ADD, {
        { 1, Descriptor::LOCAL },
        { 1, Descriptor::PARAMETER },
        { 1, Descriptor::PARAMETER }
    }, u_mod, block );

    f.set_parameter( 0, 0x7a );
    f.set_parameter( 1, 0x1234 );
    f.set_local( 0, 0x55 );
    f.set_local( 1, 0xaabb );

    f.pc( block, 1 );

    const auto actual = f.evaluate( 1 );

    SYMSALA_CHECK_EXPR( f.solvers, actual, f.value( 0x2468, 16 ) );
    SYMSALA_CHECK_EQUAL( f.state->frame().loc.func, callee );
    SYMSALA_CHECK_EQUAL( f.state->frame().loc.block, block );
    SYMSALA_CHECK_EQUAL( f.state->frame().loc.instr, 1u );
    SYMSALA_CHECK_EQUAL( f.state->frames[ 0 ].loc.instr, 3u );

    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( *f.state,
        f.local( 1 ), 2 ), f.value( 0x2468, 16 ) );
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( *f.state,
        f.local( 0 ), 1 ), f.value( 0x55, 8 ) );

    const auto caller_local = f.state->frames[ 0 ].locals[ 1 ];
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( *f.state,
        caller_local, 8 ), f.value( 0xabcdef, 64 ) );
    const auto caller_parameter = f.state->frames[ 0 ].params[ 1 ];
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( *f.state,
        caller_parameter, 8 ), f.value( 0x76543210, 64 ) );
}

SYMSALA_TEST( forked_frames_keep_independent_values_and_call_stacks )
{
    EvaluatorFixture f{ { 8 } };
    f.add_parameter( 8 );
    f.set_local( 0, 17 );
    f.set_parameter( 0, 23 );
    const auto local = f.local( 0 );
    const auto parameter = f.parameter( 0 );
    auto &parent = *f.state;
    auto &child = f.states.fork( parent );
    f.memory->store( child, local, 8, f.value( 41, 64 ) );
    f.memory->store( child, parameter, 8, f.value( 43, 64 ) );
    child.frame().loc.instr = 7;

    f.state = &child;
    const auto callee = f.add_function( { 8 }, { 8 } );
    f.enter( callee );
    f.set_local( 0, 59 );
    f.set_parameter( 0, 61 );
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( child,
        f.local( 0 ), 8 ), f.value( 59, 64 ) );
    child.frames.pop_back();

    SYMSALA_CHECK_EQUAL( parent.frame().loc.instr, 0u );
    SYMSALA_CHECK_EQUAL( child.frame().loc.instr, 7u );
    SYMSALA_CHECK_EQUAL( parent.frames.size(), 1u );
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( parent, local, 8 ),
        f.value( 17, 64 ) );
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( parent, parameter, 8 ),
        f.value( 23, 64 ) );
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( child, local, 8 ),
        f.value( 41, 64 ) );
    SYMSALA_CHECK_EXPR( f.solvers, f.memory->load( child, parameter, 8 ),
        f.value( 43, 64 ) );
}

} // namespace sala::sym::test
