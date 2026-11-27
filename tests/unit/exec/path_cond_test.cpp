#include "framework.hpp"
#include "fixture/path_cond.hpp"
#include "exec/state.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( path_condition_empty_path_has_no_constraints )
{
    PathCondFixture f;

    SYMSALA_CHECK( f.path.constraints().empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.begin(),
        .expected = f.path.end(),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::SAT,
    } );
}

SYMSALA_TEST( path_condition_literal_true_is_not_stored )
{
    PathCondFixture f;

    f.path.add( f.ctx.bool_val( true ) );
    f.path.add( f.ctx.bool_val( true ) );

    SYMSALA_CHECK( f.path.constraints().empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.begin(),
        .expected = f.path.end(),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::SAT,
    } );
}

SYMSALA_TEST( path_condition_constraints_keep_insertion_order )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    f.path.add( a );
    f.path.add( f.ctx.bool_val( true ) );
    f.path.add( !b );

    const auto constraints = f.path.constraints();

    SYMSALA_CHECK_EQUAL( {
        .actual = constraints.size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = constraints[ 0 ],
        .expected = a,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = constraints[ 1 ],
        .expected = !b,
    } );

    auto entry = f.path.begin();

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = *entry,
        .expected = a,
    } );

    ++entry;

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = *entry,
        .expected = !b,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = ++entry,
        .expected = f.path.end(),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::SAT,
    } );
}

SYMSALA_TEST( path_condition_literal_false_is_retained )
{
    PathCondFixture f;

    f.path.add( f.ctx.bool_val( false ) );
    f.path.add( f.ctx.bool_val( true ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK( f.path.constraints()[ 0 ].is_false() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

SYMSALA_TEST( path_condition_contradictory_constraints_are_not_discarded )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );
    f.path.add( !a );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.path.constraints()[ 0 ],
        .expected = a,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.path.constraints()[ 1 ],
        .expected = !a,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

SYMSALA_TEST( path_condition_copies_isolate_subsequent_constraints )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    f.path.add( a );
    auto child = f.path;
    f.path.add( b );
    child.add( !b );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = child.constraints()[ 0 ],
        .expected = a,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = child.constraints()[ 1 ],
        .expected = !b,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.path.constraints()[ 1 ],
        .expected = b,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::SAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( child ),
        .expected = smt::SolverStatus::SAT,
    } );
}

SYMSALA_TEST( path_condition_assignment_replaces_contents_and_owner )
{
    PathCondFixture f;

    smt::Context other( smt::ProviderKind::Z3 );
    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );
    exec::PathCond assigned;
    assigned.add( other.terms().bool_val( false ) );
    assigned = f.path;
    assigned.add( f.ctx.bool_val( false ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = assigned.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = assigned.constraints()[ 0 ],
        .expected = a,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::SAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( assigned ),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

SYMSALA_TEST( path_condition_invalid_or_nonboolean_constraints_do_not_modify_the_path )
{
    PathCondFixture f;

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( Expr{} ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( f.ctx.bv_val( 1, 1 ) ) );
    SYMSALA_CHECK( f.path.constraints().empty() );

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( Expr{} ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( f.ctx.bv_val( 0, 8 ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.path.constraints()[ 0 ],
        .expected = a,
    } );
}

SYMSALA_TEST( path_condition_foreign_constraints_including_true_are_rejected )
{
    PathCondFixture f;

    smt::Context other( smt::ProviderKind::Z3 );
    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    f.path.add( a );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( other.terms().bool_val( true ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( other.terms().bool_val( false ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.path.constraints()[ 0 ],
        .expected = a,
    } );
}

SYMSALA_TEST( path_condition_ignored_true_still_binds_the_owner_after_copying )
{
    PathCondFixture f;

    smt::Context other( smt::ProviderKind::Z3 );
    f.path.add( f.ctx.bool_val( true ) );
    auto child = f.path;

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.add( other.terms().bool_val( false ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        child.add( other.terms().bool_val( true ) ) );
    SYMSALA_CHECK( f.path.constraints().empty() );
    SYMSALA_CHECK( child.constraints().empty() );

    child.add( f.ctx.bool_val( false ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( child ),
        .expected = smt::SolverStatus::UNSAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::SAT,
    } );
}

SYMSALA_TEST( path_condition_state_manager_forks_inherit_and_isolate_paths )
{
    PathCondFixture f;

    ExecStatistics _stats;
    exec::StateManager states( _stats );
    auto &parent = states.create( mem::State{} );
    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );

    SYMSALA_CHECK( parent.path_cond.constraints().empty() );

    parent.path_cond.add( a );
    auto &child = states.fork( parent );
    parent.path_cond.add( b );
    child.path_cond.add( !b );
    auto &unrelated = states.create( mem::State{} );

    SYMSALA_CHECK( parent.id != child.id );
    SYMSALA_CHECK( unrelated.path_cond.constraints().empty() );
    SYMSALA_CHECK_EQUAL( {
        .actual = parent.path_cond.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.path_cond.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = child.path_cond.constraints()[ 0 ],
        .expected = a,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = parent.path_cond.constraints()[ 1 ],
        .expected = b,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( parent.path_cond ),
        .expected = smt::SolverStatus::SAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( child.path_cond ),
        .expected = smt::SolverStatus::SAT,
    } );
}

} // namespace sala::sym::test
