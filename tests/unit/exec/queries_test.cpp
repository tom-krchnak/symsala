#include "framework.hpp"
#include "fixture/helpers.hpp"
#include "fixture/queries.hpp"
#include "smt_be/z3/division_seed.hpp"

#include <array>

namespace sala::sym::test
{

SYMSALA_TEST( division_seed_models )
{
    z3::context ctx;
    const auto x = ctx.bv_const( "x", 64 );
    const auto y = ctx.bv_const( "y", 64 );
    const auto quotient = ( x + y ) / ctx.bv_val( 13, 64 );
    z3::expr_vector formulas( ctx );
    formulas.push_back( quotient == ctx.bv_val( 0, 64 ) );

    const auto model = smt::division_seed_model( formulas );
    SYMSALA_CHECK( model );
    SYMSALA_CHECK( model->eval( formulas[ 0 ], true ).simplify().is_true() );
    SYMSALA_CHECK( model->eval( ctx.bv_const( "unused", 32 ), true ).is_numeral() );

    formulas.push_back( quotient != ctx.bv_val( 0, 64 ) );
    SYMSALA_CHECK( !smt::division_seed_model( formulas ) );

    z3::expr_vector no_division( ctx );
    no_division.push_back( x == y );
    SYMSALA_CHECK( !smt::division_seed_model( no_division ) );

    z3::expr_vector unsupported( ctx );
    unsupported.push_back( quotient == ctx.bv_val( 0, 64 ) );
    unsupported.push_back( ctx.function( "f", ctx.bv_sort( 64 ), ctx.bv_sort( 64 ) )( x ) == y );
    SYMSALA_CHECK( !smt::division_seed_model( unsupported ) );
}

SYMSALA_TEST( division_assumptions_and_model_invalidation )
{
    QueriesFixture f;
    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 64 ) );
    const auto zero = f.ctx.bv_zero( 64 );
    const auto divisor = f.ctx.bv_val( 13, 64 );
    auto solver = f.solvers.create();
    solver.add( sdiv( x, divisor ) == zero );

    SYMSALA_CHECK( solver.check_assuming( x == zero ) == smt::SolverStatus::SAT );
    SYMSALA_CHECK( solver.model().eval( x ).identical( zero ) );
    SYMSALA_CHECK( solver.check_assuming( x == divisor ) == smt::SolverStatus::UNSAT );
    SYMSALA_CHECK( solver.check() == smt::SolverStatus::SAT );

    solver.add( x == divisor );
    SYMSALA_CHECK( solver.check() == smt::SolverStatus::UNSAT );
    solver.reset();
    solver.add( x == divisor );
    SYMSALA_CHECK( solver.check() == smt::SolverStatus::SAT );
    SYMSALA_CHECK( solver.model().eval( x ).identical( divisor ) );
}

SYMSALA_TEST( coherent_tuple_model )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 32 ) );
    const auto y = f.ctx.fresh( "y", f.ctx.bv_sort( 32 ) );
    const auto unused = f.ctx.fresh( "unused", f.ctx.bv_sort( 32 ) );
    const std::array terms{ x, y, unused };
    const std::array constraints{ x + y == f.ctx.bv_val( 42, 32 ) };
    const auto result = f.queries.get_values( terms, constraints );

    SYMSALA_CHECK( result.has_value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = result.value().size(),
        .expected = 3u,
    } );

    const auto xv = *result.value()[ 0 ].numeral_u64();
    const auto yv = *result.value()[ 1 ].numeral_u64();

    SYMSALA_CHECK_EQUAL( {
        .actual = static_cast< u32 >( xv + yv ),
        .expected = 42u,
    } );
    SYMSALA_CHECK( result.value()[ 2 ].numeral_u64().has_value() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f._stats.solver.queries,
        .expected = statistics_count( 1 ),
    } );

    const auto empty = f.queries.get_values( {} );

    SYMSALA_CHECK( empty.has_value() && empty.value().empty() );

    const std::array impossible{ f.ctx.bool_val( false ) };
    SYMSALA_CHECK( f.queries.get_values( {}, impossible ).is_unsat() );

    const std::array invalid{ Expr{} };
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.queries.get_values( invalid ) );
}

SYMSALA_TEST( query_statistics )
{
    QueriesFixture f;

    const auto yes = f.ctx.bool_val( true );
    const auto no = f.ctx.bool_val( false );
    const auto value = f.ctx.bv_val( 7, 8 );
    const std::array impossible{ no };

    SYMSALA_CHECK( f.answer( f.queries.may_be_true( yes ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.may_be_true( no ) ) );
    SYMSALA_CHECK( f.answer( f.queries.must_be_true( yes ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( no ) ) );
    SYMSALA_CHECK( f.queries.get_value( value ).has_value() );
    SYMSALA_CHECK( f.queries.get_value( value, impossible ).is_unsat() );

    const u64 expected = statistics_count( 3 );
    const auto &stats = f._stats.solver;

    SYMSALA_CHECK_EQUAL( {
        .actual = stats.queries,
        .expected = 2 * expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.sat,
        .expected = expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.unsat,
        .expected = expected,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.unknown,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.timeouts,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.unsupported,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.failures,
        .expected = 0u,
    } );

    if constexpr ( Statistics::enabled )
        SYMSALA_CHECK( stats.time_ns > 0 );
    else
    {
        SYMSALA_CHECK_EQUAL( {
            .actual = stats.time_ns,
            .expected = 0u,
        } );
    }

    f._stats = {};

    SYMSALA_CHECK( f.answer( f.queries.may_be_true( yes ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.queries,
        .expected = statistics_count( 1 ),
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.unsat,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f._stats.exec.states,
        .expected = 0u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f._stats.eval.instructions,
        .expected = 0u,
    } );
}

SYMSALA_TEST( result_accessors )
{
    exec::QueryResult< bool > answer = false;
    const auto &constant_answer = answer;

    SYMSALA_CHECK( answer.has_value() );
    SYMSALA_CHECK( !answer.is_unsat() && !answer.is_failure() );
    SYMSALA_CHECK( !constant_answer.value() );
    answer.value() = true;
    SYMSALA_CHECK( constant_answer.value() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        answer.failure() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        constant_answer.failure() );

    exec::QueryResult< bool > unsat = exec::QueryUnsatisfiable{};
    const auto &constant_unsat = unsat;

    SYMSALA_CHECK( unsat.is_unsat() );
    SYMSALA_CHECK( !unsat.has_value() && !unsat.is_failure() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        unsat.value() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        constant_unsat.value() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        unsat.failure() );

    exec::QueryResult< bool > failure = exec::QueryFailure{
        exec::QueryFailureKind::Timeout, "timeout" };
    const auto &constant_failure = failure;

    SYMSALA_CHECK( failure.is_failure() );
    SYMSALA_CHECK( !failure.has_value() && !failure.is_unsat() );
    SYMSALA_CHECK_EQUAL( {
        .actual = constant_failure.failure().kind,
        .expected = exec::QueryFailureKind::Timeout,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = failure.failure().reason,
        .expected = "timeout",
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        failure.value() );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        constant_failure.value() );
}

SYMSALA_TEST( literal_conditions )
{
    QueriesFixture f;

    const auto yes = f.ctx.bool_val( true );
    const auto no = f.ctx.bool_val( false );

    SYMSALA_CHECK( f.answer( f.queries.may_be_true( yes ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.may_be_true( no ) ) );
    SYMSALA_CHECK( f.answer( f.queries.must_be_true( yes ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( no ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = &f.queries.expr_ctx(),
        .expected = &f.ctx,
    } );
}

SYMSALA_TEST( unconstrained_boolean )
{
    QueriesFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );

    SYMSALA_CHECK( f.answer( f.queries.may_be_true( a ) ) );
    SYMSALA_CHECK( f.answer( f.queries.may_be_true( !a ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( a ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( !a ) ) );
}

SYMSALA_TEST( unchanged_path )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
    const auto seven = x == f.ctx.bv_val( 7, 8 );
    const auto nine = x == f.ctx.bv_val( 9, 8 );
    f.path.add( seven );
    const auto &constraints = f.path.constraints();


    SYMSALA_CHECK( f.answer( f.queries.may_be_true( seven, constraints ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.may_be_true( nine, constraints ) ) );
    SYMSALA_CHECK( f.answer( f.queries.must_be_true( seven, constraints ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( nine, constraints ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = constraints.size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = constraints[ 0 ],
        .expected = seven,
    } );
}

SYMSALA_TEST( replaced_assumptions )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
    const auto seven = x == f.ctx.bv_val( 7, 8 );
    const auto nine = x == f.ctx.bv_val( 9, 8 );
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
}

SYMSALA_TEST( local_assumptions )
{
    QueriesFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    f.path.add( a );
    const auto &constraints = f.path.constraints();
    const std::array local{ a, b };


    SYMSALA_CHECK( f.answer( f.queries.must_be_true( b, local ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( b, constraints ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = constraints.size(),
        .expected = 1u,
    } );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = constraints[ 0 ],
        .expected = a,
    } );
}

SYMSALA_TEST( contradictory_assumptions )
{
    QueriesFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const std::array impossible{ a, !a };
    const auto yes = f.ctx.bool_val( true );
    const auto no = f.ctx.bool_val( false );

    SYMSALA_CHECK( !f.answer( f.queries.may_be_true( yes, impossible ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.may_be_true( a, impossible ) ) );
    SYMSALA_CHECK( f.answer( f.queries.must_be_true( no, impossible ) ) );
    SYMSALA_CHECK( f.answer( f.queries.must_be_true( a, impossible ) ) );
    SYMSALA_CHECK( f.queries.get_value( a, impossible ).is_unsat() );
    SYMSALA_CHECK( f.answer( f.queries.may_be_true( yes ) ) );
}

SYMSALA_TEST( false_assumption )
{
    QueriesFixture f;

    const std::array impossible{ f.ctx.bool_val( false ) };
    const auto value = f.ctx.bv_val( 7, 8 );

    SYMSALA_CHECK( !f.answer( f.queries.may_be_true(
        f.ctx.bool_val( true ), impossible ) ) );
    SYMSALA_CHECK( f.queries.get_value( value, impossible ).is_unsat() );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.value( f.queries.get_value( value ) ),
        .expected = value,
    } );
}

SYMSALA_TEST( correlated_model )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
    const auto y = f.ctx.fresh( "y", f.ctx.bv_sort( 8 ) );
    const auto sum = x + f.ctx.bv_val( 1, 8 );
    const std::array assumptions{ x == f.ctx.bv_val( 7, 8 ), y == sum };
    const auto value = f.value( f.queries.get_value( y, assumptions ) );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = value,
        .expected = f.ctx.bv_val( 8, 8 ),
    } );
}

SYMSALA_TEST( returned_value_lifetime )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
    Expr first;
    {
        exec::Queries queries( f.solvers, f._stats.solver );
        const std::array seven{ x == f.ctx.bv_val( 7, 8 ) };
        const std::array nine{ x == f.ctx.bv_val( 9, 8 ) };
        first = f.value( queries.get_value( x, seven ) );
        const auto second = f.value( queries.get_value( x, nine ) );

        SYMSALA_CHECK_EXPR( f.solvers, {
            .actual = second,
            .expected = f.ctx.bv_val( 9, 8 ),
        } );
    }

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = first,
        .expected = f.ctx.bv_val( 7, 8 ),
    } );
    SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = first,
        .expected = f.ctx.bv_val( 7, 8 ),
    } );
}

SYMSALA_TEST( boolean_and_wide_values )
{
    QueriesFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const std::array assumptions{ a };

    SYMSALA_CHECK( f.value( f.queries.get_value( a, assumptions ) ).is_true() );

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 128 ) );
    const auto expected = shl( f.ctx.bv_val( 1, 128 ), f.ctx.bv_val( 100, 128 ) );
    const std::array wide{ x == expected };
    const auto value = f.value( f.queries.get_value( x, wide ) );

    SYMSALA_CHECK_EQUAL( {
        .actual = value.width(),
        .expected = 128u,
    } );
    SYMSALA_CHECK( value.is_numeral() );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = value,
        .expected = expected,
    } );
}

SYMSALA_TEST( model_not_unique )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
    const auto sampled = f.value( f.queries.get_value( x ) );
    const auto equals_sample = x == sampled;

    SYMSALA_CHECK( sampled.is_numeral() );
    SYMSALA_CHECK( f.answer( f.queries.may_be_true( equals_sample ) ) );
    SYMSALA_CHECK( !f.answer( f.queries.must_be_true( equals_sample ) ) );

    const std::array fixed{ x == f.ctx.bv_val( 7, 8 ) };
    const auto unique = f.value( f.queries.get_value( x, fixed ) );

    SYMSALA_CHECK( f.answer( f.queries.must_be_true(
        x == unique, fixed ) ) );
}

SYMSALA_TEST( model_sort_validation )
{
    QueriesFixture f;

    auto solver = f.solvers.create();

    SYMSALA_CHECK_EQUAL( {
        .actual = solver.check(),
        .expected = smt::SolverStatus::SAT,
    } );

    auto model = solver.model();

    SYMSALA_CHECK( model.eval_bool( f.ctx.bool_val( true ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = model.eval_bv( f.ctx.bv_val( 7, 8 ) ),
        .expected = "7",
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        model.eval_bool( f.ctx.bv_val( 7, 8 ) ) );
    SYMSALA_CHECK_THROWS_AS( exc::Assert,
        model.eval_bv( f.ctx.bool_val( true ) ) );
}

SYMSALA_TEST( independent_sessions )
{
    QueriesFixture f;

    SolverStatistics _stats;
    exec::Queries other( f.solvers, _stats );
    auto solver = f.solvers.create();
    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const std::array first{ a };
    const std::array second{ !a };
    solver.add( !a );

    SYMSALA_CHECK( f.answer( f.queries.must_be_true( a, first ) ) );
    SYMSALA_CHECK( f.answer( other.must_be_true( !a, second ) ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = solver.check(),
        .expected = smt::SolverStatus::SAT,
    } );
    SYMSALA_CHECK( !solver.model().eval_bool( a ) );
    SYMSALA_CHECK( f.answer( f.queries.must_be_true( a, first ) ) );
}

SYMSALA_TEST( native_model_lifetime )
{
    QueriesFixture f;

    const auto x = f.ctx.fresh( "x", f.ctx.bv_sort( 8 ) );
    const auto make_model = [ & ]( u64 value )
    {
        auto solver = f.solvers.create();
        solver.add( x == f.ctx.bv_val( value, 8 ) );
        const std::array terms{ x };
        solver.prepare_model_terms( terms );

        SYMSALA_CHECK_EQUAL( {
            .actual = solver.check(),
            .expected = smt::SolverStatus::SAT,
        } );

        return solver.model();
    };

    auto first = make_model( 7 );
    auto moved = std::move( first );
    auto assigned = make_model( 9 );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = assigned.eval( x ),
        .expected = f.ctx.bv_val( 9, 8 ),
    } );
    assigned = std::move( moved );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = assigned.eval( x ),
        .expected = f.ctx.bv_val( 7, 8 ),
    } );
    SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = assigned.eval( x ),
        .expected = f.ctx.bv_val( 7, 8 ),
    } );
}

SYMSALA_TEST( invalid_conditions )
{
    QueriesFixture f;
    smt::Context other( smt::ProviderKind::Z3 );

    for ( const auto &condition : { Expr{}, f.ctx.bv_val( 1, 1 ),
        other.terms().bool_val( false ) } )
    {
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.may_be_true( condition ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.must_be_true( condition ) );
    }

    SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
}

SYMSALA_TEST( invalid_assumptions )
{
    QueriesFixture f;
    smt::Context other( smt::ProviderKind::Z3 );

    for ( const auto &assumption : { Expr{}, f.ctx.bv_val( 0, 8 ),
        other.terms().bool_val( true ) } )
    {
        const std::array invalid{ assumption };
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.may_be_true(
                f.ctx.bool_val( false ), invalid ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.must_be_true(
                f.ctx.bool_val( true ), invalid ) );
        SYMSALA_CHECK_THROWS_AS( exc::Error,
            f.queries.get_value(
                f.ctx.bv_val( 7, 8 ), invalid ) );
    }

    SYMSALA_CHECK( f.answer( f.queries.may_be_true( f.ctx.bool_val( true ) ) ) );
}

SYMSALA_TEST( invalid_value_terms )
{
    QueriesFixture f;

    smt::Context other( smt::ProviderKind::Z3 );

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.queries.get_value( Expr{} ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.queries.get_value( other.terms().bv_val( 7, 8 ) ) );

    const auto expected = f.ctx.bv_val( 9, 8 );

    SYMSALA_CHECK_EXPR( f.solvers, {
        .actual = f.value( f.queries.get_value( expected ) ),
        .expected = expected,
    } );
}

} // namespace sala::sym::test
