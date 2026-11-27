#include "framework.hpp"
#include "fixture/executor.hpp"

#include <limits>


namespace sala::sym::test
{

using D = Descriptor;

SYMSALA_TEST( internal_calls )
{
    for ( const auto bits : { 32u, 64u } )
    {
        const auto prefix = std::to_string( bits ) + '_';
        const auto ptr = bits / 8;

        subtest( prefix + "nested_calls_copy_typed_arguments_and_resume_once", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4, ptr } );
            const auto wrapper = f.function( "wrapper", {}, { ptr, 4 } );
            const auto leaf = f.function( "leaf", { 4, 4 }, { ptr, 4, 2, 1 } );
            const auto five = f.constant( 5, 4 );
            const auto seven = f.constant( 7, 2 );
            const auto two = f.constant( 2, 1 );

            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::CALL, "flc", { wrapper, 1, five } );
            auto good = f.expect_equal( main, 0, { 0, D::LOCAL }, 14, 4 );
            f.emit( main, good, Opcode::CALL, "fll", { wrapper, 1, 0 } );
            good = f.expect_equal( main, good, { 0, D::LOCAL }, 23, 4 );
            f.emit( main, good, Opcode::RET );

            f.emit( wrapper, 0, Opcode::CALL, "fppcc", { leaf, 0, 1, seven, two } );
            f.emit( wrapper, 0, Opcode::RET );

            f.emit( leaf, 0, Opcode::EXTEND, "lp", { 0, 2 }, "u" );
            f.emit( leaf, 0, Opcode::EXTEND, "lp", { 1, 3 }, "u" );
            f.emit( leaf, 0, Opcode::ADD, "lll", { 0, 0, 1 }, "u" );
            f.emit( leaf, 0, Opcode::ADD, "llp", { 0, 0, 1 }, "u" );
            f.emit( leaf, 0, Opcode::STORE, "pl", { 0, 0 } );
            f.emit( leaf, 0, Opcode::RET );

            for ( unsigned run = 0; run < 2; ++run )
            {
                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                f.completed();
                SYMSALA_CHECK_EQUAL( f.executor->num_states(), 1u );
            }
        } );

        for ( const auto mutual : { false, true } )
        {
            subtest( prefix + ( mutual ? "mutual_recursion" : "recursion" ), [ = ]
            {
                ExecutorFixture f( bits );
                const auto main = f.function( "main", { 4, ptr } );
                const auto factorial = f.function( "factorial", { 1, 4, 4, ptr }, { ptr, 4 } );
                const auto other = mutual
                    ? f.function( "other", { 1, 4, 4, ptr }, { ptr, 4 } ) : factorial;
                const auto zero = f.constant( 0, 4 );
                const auto one = f.constant( 1, 4 );
                const auto four = f.constant( 4, 4 );

                f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
                f.emit( main, 0, Opcode::CALL, "flc", { factorial, 1, four } );
                const auto good = f.expect_equal( main, 0, { 0, D::LOCAL }, 24, 4 );
                f.emit( main, good, Opcode::RET );

                for ( unsigned i = 0; i < ( mutual ? 2u : 1u ); ++i )
                {
                    const auto function = i == 0 ? factorial : other;
                    const auto callee = i == 0 ? other : factorial;
                    const auto recurse = f.block( function );
                    const auto base = f.block( function );
                    f.emit( function, 0, Opcode::EQUAL, "lpc", { 0, 1, zero }, "u" );
                    f.emit( function, 0, Opcode::BRANCH, "l", { 0 } );
                    auto &branch = f.program.function_ref( function ).basic_block_ref( 0 );
                    branch.push_back_successor( recurse );
                    branch.push_back_successor( base );

                    f.emit( function, base, Opcode::STORE, "pc", { 0, one } );
                    f.emit( function, base, Opcode::RET );

                    f.emit( function, recurse, Opcode::SUB, "lpc", { 1, 1, one }, "u" );
                    f.emit( function, recurse, Opcode::ADDRESS, "ll", { 3, 2 } );
                    f.emit( function, recurse, Opcode::CALL, "fll", { callee, 3, 1 } );
                    f.emit( function, recurse, Opcode::MUL, "llp", { 2, 2, 1 }, "u" );
                    f.emit( function, recurse, Opcode::STORE, "pl", { 0, 2 } );
                    f.emit( function, recurse, Opcode::RET );
                }

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
                f.completed();
            } );
        }

        subtest( prefix + "return_preserves_caller_memory_but_retires_callee_storage", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4, ptr, ptr, ptr } );
            const auto writer = f.function( "writer", { 4, ptr }, { ptr, ptr } );
            const auto nine = f.constant( 9, 4 );
            const auto global = f.global( 4 );

            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 3, 2 } );
            f.emit( main, 0, Opcode::CALL, "fll", { writer, 1, 3 } );
            auto good = f.expect_equal( main, 0, { 0, D::LOCAL }, 9, 4 );
            good = f.expect_equal( main, good, { global, D::STATIC }, 9, 4 );
            f.emit( main, good, Opcode::LOAD, "ll", { 0, 2 } );
            f.emit( main, good, Opcode::RET );

            f.emit( writer, 0, Opcode::STORE, "pc", { 0, nine } );
            f.emit( writer, 0, Opcode::COPY, "sc", { global, nine } );
            f.emit( writer, 0, Opcode::COPY, "lc", { 0, nine } );
            f.emit( writer, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( writer, 0, Opcode::STORE, "pl", { 1, 1 } );
            f.emit( writer, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::UseAfterLifetime );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, main );
        } );

        subtest( prefix + "argument_fault_does_not_enter_the_callee", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4 } );
            const auto callee = f.function( "callee", {}, { 4 } );
            f.emit( main, 0, Opcode::CALL, "fl", { callee, 0 } );
            f.emit( main, 0, Opcode::RET );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, main );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
        } );

        for ( const auto wrong_width : { false, true } )
        {
            subtest( prefix + ( wrong_width ? "argument_width" : "argument_count" ), [ = ]
            {
                ExecutorFixture f( bits );
                const auto main = f.function();
                const auto callee = f.function( "callee", {}, { 4 } );
                const auto argument = f.constant( 7, 2 );
                if ( wrong_width )
                    f.emit( main, 0, Opcode::CALL, "fc", { callee, argument } );
                else
                    f.emit( main, 0, Opcode::CALL, "f", { callee } );
                f.emit( main, 0, Opcode::RET );
                f.emit( callee, 0, Opcode::RET );

                SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Incomplete );
                f.incomplete();
                SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
                SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, main );
                SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
            } );
        }

        subtest( prefix + "callee_fault_does_not_resume_the_caller", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            const auto callee = f.function( "callee", { 4, 4 } );
            f.emit( main, 0, Opcode::CALL, "f", { callee } );
            f.emit( main, 0, Opcode::__INVALID__ );
            f.emit( callee, 0, Opcode::COPY, "ll", { 0, 1 } );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.fault( mem::FaultKind::Uninitialized );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 2u );
            SYMSALA_CHECK_EQUAL( f.state().frames[ 0 ].loc.instr, 0u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, callee );
        } );

        subtest( prefix + "setup_resource_failure_propagates_without_entering", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function();
            const auto huge = bits == 32 ? u64( std::numeric_limits< u32 >::max() )
                : std::numeric_limits< u64 >::max();
            const auto callee = f.function( "callee", { 4, huge }, { 4 } );
            const auto argument = f.constant( 7, 4 );
            f.emit( main, 0, Opcode::CALL, "fc", { callee, argument } );
            f.emit( main, 0, Opcode::__INVALID__ );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_THROWS_AS( f.run(), exc::ExecError );
            f.incomplete( mem::IncompleteKind::ResourceLimit );
            SYMSALA_CHECK_EQUAL( f.state().frames.size(), 1u );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->func, main );
            SYMSALA_CHECK_EQUAL( f.state().terminal->location->instr, 0u );
            SYMSALA_CHECK_EQUAL( f.executor->analysis().result(),
                AnalysisResult::Incomplete );
        } );

        subtest( prefix + "defined_nondet_name_executes_its_body", [ = ]
        {
            ExecutorFixture f( bits );
            const auto main = f.function( "main", { 4, ptr } );
            const auto callee = f.function( "__VERIFIER_nondet_int", {}, { ptr } );
            const auto value = f.constant( 42, 4 );
            f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
            f.emit( main, 0, Opcode::CALL, "fl", { callee, 1 } );
            const auto good = f.expect_equal( main, 0, { 0, D::LOCAL }, 42, 4 );
            f.emit( main, good, Opcode::RET );
            f.emit( callee, 0, Opcode::STORE, "pc", { 0, value } );
            f.emit( callee, 0, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
            SYMSALA_CHECK( f.state().inputs.empty() );
        } );

        subtest( prefix + "initializer_can_call_an_internal_helper", [ = ]
        {
            ExecutorFixture f( bits );
            const auto init = f.function( sala::Program::static_initializer_name() );
            const auto main = f.function();
            const auto helper = f.function( "helper" );
            const auto global = f.global( 4 );
            const auto value = f.constant( 17, 4 );
            f.emit( init, 0, Opcode::CALL, "f", { helper } );
            f.emit( init, 0, Opcode::RET );
            f.emit( helper, 0, Opcode::COPY, "sc", { global, value } );
            f.emit( helper, 0, Opcode::RET );
            const auto good = f.expect_equal( main, 0, { global, D::STATIC }, 17, 4 );
            f.emit( main, good, Opcode::RET );

            SYMSALA_CHECK_EQUAL( f.run(), exec::RunResult::Exhausted );
            f.completed();
        } );
    }
}

} // namespace sala::sym::test
