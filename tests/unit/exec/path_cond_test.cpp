#include "framework.hpp"
#include "fixture/path_cond.hpp"
#include "exec/state.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( path_condition )
{
    subtest( "empty_path_has_no_constraints", []
    {
        PathCondFixture f;

        SYMSALA_CHECK( f.path.constraints().empty() );
        SYMSALA_CHECK( f.path.begin() == f.path.end() );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::SAT );
    } );

    subtest( "literal_true_is_not_stored", []
    {
        PathCondFixture f;
        f.path.add( f.ctx.bool_val( true ) );
        f.path.add( f.ctx.bool_val( true ) );

        SYMSALA_CHECK( f.path.constraints().empty() );
        SYMSALA_CHECK( f.path.begin() == f.path.end() );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::SAT );
    } );

    subtest( "constraints_keep_insertion_order", []
    {
        PathCondFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        const auto not_b = f.ctx.make( Expr::Op::Not, b );
        f.path.add( a );
        f.path.add( f.ctx.bool_val( true ) );
        f.path.add( not_b );

        const auto constraints = f.path.constraints();
        SYMSALA_CHECK_EQUAL( constraints.size(), 2u );
        SYMSALA_CHECK_EXPR( f.solvers, constraints[ 0 ], a );
        SYMSALA_CHECK_EXPR( f.solvers, constraints[ 1 ], not_b );

        auto entry = f.path.begin();
        SYMSALA_CHECK_EXPR( f.solvers, *entry, a );
        ++entry;

        SYMSALA_CHECK_EXPR( f.solvers, *entry, not_b );
        SYMSALA_CHECK( ++entry == f.path.end() );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::SAT );
    } );

    subtest( "literal_false_is_retained", []
    {
        PathCondFixture f;
        f.path.add( f.ctx.bool_val( false ) );
        f.path.add( f.ctx.bool_val( true ) );

        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 1u );
        SYMSALA_CHECK( f.path.constraints()[ 0 ].is_false() );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::UNSAT );
    } );

    subtest( "contradictory_constraints_are_not_discarded", []
    {
        PathCondFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto not_a = f.ctx.make( Expr::Op::Not, a );
        f.path.add( a );
        f.path.add( not_a );

        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 2u );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 0 ], a );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 1 ], not_a );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::UNSAT );
    } );

    subtest( "copies_isolate_subsequent_constraints", []
    {
        PathCondFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        const auto not_b = f.ctx.make( Expr::Op::Not, b );
        f.path.add( a );
        auto child = f.path;
        f.path.add( b );
        child.add( not_b );

        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 2u );
        SYMSALA_CHECK_EQUAL( child.constraints().size(), 2u );
        SYMSALA_CHECK_EXPR( f.solvers, child.constraints()[ 0 ], a );
        SYMSALA_CHECK_EXPR( f.solvers, child.constraints()[ 1 ], not_b );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 1 ], b );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::SAT );
        SYMSALA_CHECK_EQUAL( f.check( child ), smt::SolverStatus::SAT );
    } );

    subtest( "assignment_replaces_contents_and_owner", []
    {
        PathCondFixture f;
        smt::Context other( smt::ProviderKind::Z3 );
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        f.path.add( a );
        exec::PathCond assigned;
        assigned.add( other.terms().bool_val( false ) );
        assigned = f.path;
        assigned.add( f.ctx.bool_val( false ) );

        SYMSALA_CHECK_EQUAL( assigned.constraints().size(), 2u );
        SYMSALA_CHECK_EXPR( f.solvers, assigned.constraints()[ 0 ], a );
        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 1u );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::SAT );
        SYMSALA_CHECK_EQUAL( f.check( assigned ), smt::SolverStatus::UNSAT );
    } );

    subtest( "invalid_or_nonboolean_constraints_do_not_modify_the_path", []
    {
        PathCondFixture f;
        SYMSALA_CHECK_THROWS_AS( f.path.add( Expr{} ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.path.add( f.ctx.bv_val( 1, 1 ) ), exc::Error );
        SYMSALA_CHECK( f.path.constraints().empty() );

        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        f.path.add( a );
        SYMSALA_CHECK_THROWS_AS( f.path.add( Expr{} ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.path.add( f.ctx.bv_val( 0, 8 ) ), exc::Error );
        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 1u );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 0 ], a );
    } );

    subtest( "foreign_constraints_including_true_are_rejected", []
    {
        PathCondFixture f;
        smt::Context other( smt::ProviderKind::Z3 );
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        f.path.add( a );

        SYMSALA_CHECK_THROWS_AS( f.path.add( other.terms().bool_val( true ) ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.path.add( other.terms().bool_val( false ) ), exc::Error );
        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 1u );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 0 ], a );
    } );

    subtest( "ignored_true_still_binds_the_owner_after_copying", []
    {
        PathCondFixture f;
        smt::Context other( smt::ProviderKind::Z3 );
        f.path.add( f.ctx.bool_val( true ) );
        auto child = f.path;

        SYMSALA_CHECK_THROWS_AS( f.path.add( other.terms().bool_val( false ) ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( child.add( other.terms().bool_val( true ) ), exc::Error );
        SYMSALA_CHECK( f.path.constraints().empty() );
        SYMSALA_CHECK( child.constraints().empty() );
        child.add( f.ctx.bool_val( false ) );
        SYMSALA_CHECK_EQUAL( f.check( child ), smt::SolverStatus::UNSAT );
        SYMSALA_CHECK_EQUAL( f.check( f.path ), smt::SolverStatus::SAT );
    } );

    subtest( "state_manager_forks_inherit_and_isolate_paths", []
    {
        PathCondFixture f;
        exec::StateManager states;
        auto &parent = states.create( mem::State{} );
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );

        SYMSALA_CHECK( parent.path_cond.constraints().empty() );

        parent.path_cond.add( a );
        auto &child = states.fork( parent );
        parent.path_cond.add( b );
        child.path_cond.add( f.ctx.make( Expr::Op::Not, b ) );
        auto &unrelated = states.create( mem::State{} );

        SYMSALA_CHECK( parent.id != child.id );
        SYMSALA_CHECK( unrelated.path_cond.constraints().empty() );
        SYMSALA_CHECK_EQUAL( parent.path_cond.constraints().size(), 2u );
        SYMSALA_CHECK_EQUAL( child.path_cond.constraints().size(), 2u );
        SYMSALA_CHECK_EXPR( f.solvers, child.path_cond.constraints()[ 0 ], a );
        SYMSALA_CHECK_EXPR( f.solvers, parent.path_cond.constraints()[ 1 ], b );
        SYMSALA_CHECK_EQUAL( f.check( parent.path_cond ), smt::SolverStatus::SAT );
        SYMSALA_CHECK_EQUAL( f.check( child.path_cond ), smt::SolverStatus::SAT );
    } );
}

} // namespace sala::sym::test
