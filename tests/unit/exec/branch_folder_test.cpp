#include "exec/fixture/branch_folder.hpp"
#include "fixture/combinations.hpp"

#include <array>
#include <limits>


namespace sala::sym::test
{

SYMSALA_TEST( branch_folder_prepares_memory_without_committing_execution )
{
    const std::array assumption_modes = { false, true };
    for_subtests( combinations( pointer_widths, assumption_modes ),
        [ & ]( u32 bits, bool infeasible )
    {
        BranchFolderFixture f( bits );
        if ( infeasible )
            f.state.path_cond.add( f.ctx.FALSE );
        const auto constraints = f.state.path_cond.constraints().size();
        const auto solver_queries = f.stats.solver.queries;

        // Repeated preparation exercises cached recognition and discarded results.
        for ( u32 attempt = 0; attempt < 2; ++attempt )
        {
            auto prepared = f.folder.prepare_diamond( f.state, f.branch );
            SYMSALA_CHECK( prepared );
            SYMSALA_CHECK_EQUAL( {
                .actual = prepared->join,
                .expected = 3u,
            } );
            SYMSALA_CHECK_EQUAL( {
                .actual = prepared->cost,
                .expected = 2u,
            } );

            auto candidate = f.state;
            candidate.mem = std::move( prepared->memory );
            const auto expected = ite( f.condition,
                f.ctx.bv_val( 29, 8 ), f.ctx.bv_val( 17, 8 ) ).simplify();
            SYMSALA_CHECK( f.destination( candidate ).identical( expected ) );
            SYMSALA_CHECK_EQUAL( {
                .actual = f.destination( f.state ).numeral_u64(),
                .expected = opt< u64 >{ 99 },
            } );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.depth,
            .expected = 49u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.stats.eval.instructions,
            .expected = 13u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.stats.solver.queries,
            .expected = solver_queries,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.path_cond.constraints().size(),
            .expected = constraints,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.frame().loc.block,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.frame().loc.instr,
            .expected = 0u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.status(),
            .expected = exec::State::Status::Running,
        } );
        SYMSALA_CHECK( !f.state.terminal );
    } );
}

SYMSALA_TEST( branch_folder_failed_preparation_preserves_original_memory )
{
    for_subtests( combinations( pointer_widths ), [ & ]( u32 bits )
    {
        BranchFolderFixture f( bits, false );
        SYMSALA_CHECK( !f.folder.prepare_diamond( f.state, f.branch ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.destination( f.state ).numeral_u64(),
            .expected = opt< u64 >{ 99 },
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.state.depth,
            .expected = 49u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.stats.eval.instructions,
            .expected = 13u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.states.states().size(),
            .expected = 1u,
        } );
        SYMSALA_CHECK( !f.state.terminal );
    } );
}

SYMSALA_TEST( branch_folder_rejects_constant_conditions_and_depth_overflow )
{
    const std::array conditions = { false, true };
    for_subtests( combinations( pointer_widths, conditions ),
        [ & ]( u32 bits, bool condition )
    {
        BranchFolderFixture f( bits );
        f.branch.condition = f.ctx.bool_val( condition );
        SYMSALA_CHECK( !f.folder.prepare_diamond( f.state, f.branch ) );
        SYMSALA_CHECK( !f.folder.prepare_enumeration( f.state, f.branch ) );
        SYMSALA_CHECK( !f.folder.prepare_bool_tail( f.state, f.branch ) );
        SYMSALA_CHECK( !f.folder.prepare_pure_return( f.state, f.branch ) );

        f.branch.condition = f.condition;
        f.state.depth = std::numeric_limits< u64 >::max() - 1;
        SYMSALA_CHECK( !f.folder.prepare_diamond( f.state, f.branch ) );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.destination( f.state ).numeral_u64(),
            .expected = opt< u64 >{ 99 },
        } );
    } );
}

} // namespace sala::sym::test
