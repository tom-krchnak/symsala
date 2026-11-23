#include "framework.hpp"
#include "fixture/queries.hpp"

#include <array>


namespace sala::sym::test
{

SYMSALA_TEST( execution_queries )
{
    subtest( "literal_conditions", []
    {
        QueriesFixture f;
        const auto yes = f.ctx.bool_val( true );
        const auto no = f.ctx.bool_val( false );

        SYMSALA_CHECK( f.answer( f.queries.may_be_true( yes ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.may_be_true( no ) ) );
        SYMSALA_CHECK( f.answer( f.queries.must_be_true( yes ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.must_be_true( no ) ) );
        SYMSALA_CHECK( &f.queries.expr_ctx() == &f.ctx );
    } );

    subtest( "unconstrained_boolean_may_be_either_value", []
    {
        QueriesFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto not_a = f.ctx.make( Expr::Op::Not, a );

        SYMSALA_CHECK( f.answer( f.queries.may_be_true( a ) ) );
        SYMSALA_CHECK( f.answer( f.queries.may_be_true( not_a ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.must_be_true( a ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.must_be_true( not_a ) ) );
    } );

    subtest( "queries_respect_the_path_without_adding_facts_to_it", []
    {
        QueriesFixture f;
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        const auto seven = f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 7, 8 ) );
        const auto nine = f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 9, 8 ) );
        f.path.add( seven );

        SYMSALA_CHECK( f.answer( f.queries.may_be_true( seven, f.path.constraints() ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.may_be_true( nine, f.path.constraints() ) ) );
        SYMSALA_CHECK( f.answer( f.queries.must_be_true( seven, f.path.constraints() ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.must_be_true( nine, f.path.constraints() ) ) );
        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 1u );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 0 ], seven );
    } );

    subtest( "sibling_and_empty_assumptions_replace_previous_queries", []
    {
        QueriesFixture f;
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        const auto seven = f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 7, 8 ) );
        const auto nine = f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 9, 8 ) );
        const std::array first{ seven };
        const std::array second{ nine };

        for ( unsigned i = 0; i < 3; ++i )
        {
            SYMSALA_CHECK( f.answer( f.queries.must_be_true( seven, first ) ) );
            SYMSALA_CHECK( f.answer( f.queries.must_be_true( nine, second ) ) );
            SYMSALA_CHECK( !f.answer( f.queries.may_be_true( nine, first ) ) );
            SYMSALA_CHECK( f.answer( f.queries.may_be_true( nine ) ) );
            SYMSALA_CHECK( !f.answer( f.queries.must_be_true( seven ) ) );
        }
    } );

    subtest( "query_local_assumptions_do_not_become_path_constraints", []
    {
        QueriesFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
        f.path.add( a );
        const std::array local{ a, b };

        SYMSALA_CHECK( f.answer( f.queries.must_be_true( b, local ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.must_be_true( b, f.path.constraints() ) ) );
        SYMSALA_CHECK_EQUAL( f.path.constraints().size(), 1u );
        SYMSALA_CHECK_EXPR( f.solvers, f.path.constraints()[ 0 ], a );
    } );

    subtest( "contradictory_assumptions_keep_may_and_must_semantics", []
    {
        QueriesFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto not_a = f.ctx.make( Expr::Op::Not, a );
        const std::array impossible{ a, not_a };
        const auto yes = f.ctx.bool_val( true );
        const auto no = f.ctx.bool_val( false );

        SYMSALA_CHECK( !f.answer( f.queries.may_be_true( yes, impossible ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.may_be_true( a, impossible ) ) );
        SYMSALA_CHECK( f.answer( f.queries.must_be_true( no, impossible ) ) );
        SYMSALA_CHECK( f.answer( f.queries.must_be_true( a, impossible ) ) );
        SYMSALA_CHECK( std::holds_alternative< exec::QueryUnsatisfiable >(
            f.queries.get_value( a, impossible ) ) );
        SYMSALA_CHECK( f.answer( f.queries.may_be_true( yes ) ) );
    } );

    subtest( "literal_false_assumption_is_not_skipped", []
    {
        QueriesFixture f;
        const std::array impossible{ f.ctx.bool_val( false ) };
        const auto value = f.ctx.bv_val( 7, 8 );

        SYMSALA_CHECK( !f.answer( f.queries.may_be_true(
            f.ctx.bool_val( true ), impossible ) ) );
        SYMSALA_CHECK( std::holds_alternative< exec::QueryUnsatisfiable >(
            f.queries.get_value( value, impossible ) ) );
        SYMSALA_CHECK_EXPR( f.solvers, f.value( f.queries.get_value( value ) ), value );
    } );

    subtest( "model_values_respect_correlated_assumptions", []
    {
        QueriesFixture f;
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        const auto y = f.ctx.fresh( "y", f.ctx.bv_sort( 8 ) );
        const auto sum = f.ctx.make( Expr::Op::Add, x, f.ctx.bv_val( 1, 8 ) );
        const std::array assumptions{
            f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 7, 8 ) ),
            f.ctx.make( Expr::Op::Eq, y, sum ) };
        const auto value = f.value( f.queries.get_value( y, assumptions ) );

        SYMSALA_CHECK_EXPR( f.solvers, value, f.ctx.bv_val( 8, 8 ) );
    } );

    subtest( "returned_values_survive_later_queries_and_service_destruction", []
    {
        QueriesFixture f;
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        Expr first;
        {
            exec::Queries queries( f.solvers );
            const std::array seven{ f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 7, 8 ) ) };
            const std::array nine{ f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 9, 8 ) ) };
            first = f.value( queries.get_value( x, seven ) );
            const auto second = f.value( queries.get_value( x, nine ) );
            SYMSALA_CHECK_EXPR( f.solvers, second, f.ctx.bv_val( 9, 8 ) );
        }
        SYMSALA_CHECK_EXPR( f.solvers, first, f.ctx.bv_val( 7, 8 ) );
        SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
        SYMSALA_CHECK_EXPR( f.solvers, first, f.ctx.bv_val( 7, 8 ) );
    } );

    subtest( "boolean_and_wide_bitvector_values", []
    {
        QueriesFixture f;
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const std::array assumptions{ a };
        SYMSALA_CHECK( f.value( f.queries.get_value( a, assumptions ) ).is_true() );

        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 128 ) );
        const auto expected = f.ctx.make( Expr::Op::Shl,
            f.ctx.bv_val( 1, 128 ), f.ctx.bv_val( 100, 128 ) );
        const std::array wide{ f.ctx.make( Expr::Op::Eq, x, expected ) };
        const auto value = f.value( f.queries.get_value( x, wide ) );

        SYMSALA_CHECK_EQUAL( value.width(), 128u );
        SYMSALA_CHECK( value.is_numeral() );
        SYMSALA_CHECK_EXPR( f.solvers, value, expected );
    } );

    subtest( "one_model_value_is_not_a_uniqueness_proof", []
    {
        QueriesFixture f;
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        const auto sampled = f.value( f.queries.get_value( x ) );
        const auto equals_sample = f.ctx.make( Expr::Op::Eq, x, sampled );

        SYMSALA_CHECK( sampled.is_numeral() );
        SYMSALA_CHECK( f.answer( f.queries.may_be_true( equals_sample ) ) );
        SYMSALA_CHECK( !f.answer( f.queries.must_be_true( equals_sample ) ) );

        const std::array fixed{ f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( 7, 8 ) ) };
        const auto unique = f.value( f.queries.get_value( x, fixed ) );

        SYMSALA_CHECK( f.answer( f.queries.must_be_true(
            f.ctx.make( Expr::Op::Eq, x, unique ), fixed ) ) );
    } );

    subtest( "independent_services_and_native_sessions_do_not_share_assertions", []
    {
        QueriesFixture f;
        exec::Queries other( f.solvers );
        auto solver = f.solvers.create();
        const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
        const auto not_a = f.ctx.make( Expr::Op::Not, a );
        const std::array first{ a };
        const std::array second{ not_a };
        solver.add( not_a );

        SYMSALA_CHECK( f.answer( f.queries.must_be_true( a, first ) ) );
        SYMSALA_CHECK( f.answer( other.must_be_true( not_a, second ) ) );
        SYMSALA_CHECK_EQUAL( solver.check(), smt::SolverStatus::SAT );
        SYMSALA_CHECK( !solver.model().eval_bool( a ) );
        SYMSALA_CHECK( f.answer( f.queries.must_be_true( a, first ) ) );
    } );

    subtest( "native_model_snapshots_survive_moves_and_session_destruction", []
    {
        QueriesFixture f;
        const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
        const auto make_model = [ & ]( u64 value )
        {
            auto solver = f.solvers.create();
            solver.add( f.ctx.make( Expr::Op::Eq, x, f.ctx.bv_val( value, 8 ) ) );
            const std::array terms{ x };
            solver.prepare_model_terms( terms );

            SYMSALA_CHECK_EQUAL( solver.check(), smt::SolverStatus::SAT );
            return solver.model();
        };

        auto first = make_model( 7 );
        auto moved = std::move( first );
        auto assigned = make_model( 9 );

        SYMSALA_CHECK_EXPR( f.solvers, assigned.eval( x ), f.ctx.bv_val( 9, 8 ) );
        assigned = std::move( moved );
        SYMSALA_CHECK_EXPR( f.solvers, assigned.eval( x ), f.ctx.bv_val( 7, 8 ) );
        SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
        SYMSALA_CHECK_EXPR( f.solvers, assigned.eval( x ), f.ctx.bv_val( 7, 8 ) );
    } );

    subtest( "invalid_or_foreign_conditions_are_caller_errors", []
    {
        QueriesFixture f;
        smt::Context other( smt::ProviderKind::Z3 );
        for ( const auto &condition : { Expr{}, f.ctx.bv_val( 1, 1 ),
            other.terms().bool_val( false ) } )
        {
            SYMSALA_CHECK_THROWS_AS( f.queries.may_be_true( condition ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.queries.must_be_true( condition ), exc::Error );
        }

        SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
    } );

    subtest( "invalid_assumptions_are_checked_even_for_literal_conditions", []
    {
        QueriesFixture f;
        smt::Context other( smt::ProviderKind::Z3 );
        for ( const auto &assumption : { Expr{}, f.ctx.bv_val( 0, 8 ),
            other.terms().bool_val( true ) } )
        {
            const std::array invalid{ assumption };
            SYMSALA_CHECK_THROWS_AS( f.queries.may_be_true(
                f.ctx.bool_val( false ), invalid ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.queries.must_be_true(
                f.ctx.bool_val( true ), invalid ), exc::Error );
            SYMSALA_CHECK_THROWS_AS( f.queries.get_value(
                f.ctx.bv_val( 7, 8 ), invalid ), exc::Error );
        }

        SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
    } );

    subtest( "invalid_or_foreign_value_terms_are_caller_errors", []
    {
        QueriesFixture f;
        smt::Context other( smt::ProviderKind::Z3 );

        SYMSALA_CHECK_THROWS_AS( f.queries.get_value( Expr{} ), exc::Error );
        SYMSALA_CHECK_THROWS_AS( f.queries.get_value(
            other.terms().bv_val( 7, 8 ) ), exc::Error );

        const auto expected = f.ctx.bv_val( 9, 8 );
        SYMSALA_CHECK_EXPR( f.solvers, f.value( f.queries.get_value( expected ) ), expected );
    } );
}

} // namespace sala::sym::test
