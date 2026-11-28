#include "framework.hpp"
#include "fixture/path_cond.hpp"
#include "exec/state.hpp"
#include "fixture/combinations.hpp"

namespace sala::sym::test
{

SYMSALA_TEST( empty_path )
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

SYMSALA_TEST( ignored_true )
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

SYMSALA_TEST( insertion_order )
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

SYMSALA_TEST( retained_false )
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

SYMSALA_TEST( retained_contradictions )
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

SYMSALA_TEST( copy_isolation )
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

SYMSALA_TEST( assignment )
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

SYMSALA_TEST( invalid_constraints )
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

SYMSALA_TEST( foreign_constraints )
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

SYMSALA_TEST( true_binds_owner )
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

SYMSALA_TEST( state_fork_isolation )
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

SYMSALA_TEST( identity_deduplication )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const auto equivalent = f.ctx.make( Expr::Op::And, a, f.ctx.TRUE );
    f.path.add( a );
    f.path.add( b );
    f.path.add( a );
    f.path.add( equivalent );
    f.path.add( equivalent );
    f.path.add( f.ctx.FALSE );
    f.path.add( f.ctx.FALSE );

    SYMSALA_CHECK( !a.identical( equivalent ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 4u,
    } );
    SYMSALA_CHECK( f.path.constraints()[ 0 ].identical( a ) );
    SYMSALA_CHECK( f.path.constraints()[ 1 ].identical( b ) );
    SYMSALA_CHECK( f.path.constraints()[ 2 ].identical( equivalent ) );
    SYMSALA_CHECK( f.path.constraints()[ 3 ].is_false() );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( f.path ),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

SYMSALA_TEST( copied_index_isolation )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    f.path.add( a );
    auto child = f.path;
    f.path.add( b );
    child.add( !b );
    f.path.add( a );
    child.add( a );
    child.add( !b );
    exec::PathCond assigned;
    assigned.add( f.ctx.FALSE );
    assigned = child;
    assigned.add( !b );
    assigned.add( b );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = child.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = assigned.constraints().size(),
        .expected = 3u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( child ),
        .expected = smt::SolverStatus::SAT,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.check( assigned ),
        .expected = smt::SolverStatus::UNSAT,
    } );
}

SYMSALA_TEST( literal_truth )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    SYMSALA_CHECK( !f.path.known_truth( a ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( f.ctx.TRUE ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( f.ctx.FALSE ),
        .expected = opt< bool >{ false },
    } );
    f.path.add( a );
    f.path.add( !b );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( !a ),
        .expected = opt< bool >{ false },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( b ),
        .expected = opt< bool >{ false },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( !b ),
        .expected = opt< bool >{ true },
    } );
}

SYMSALA_TEST( stored_conjuncts )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const auto conjunction = a && !b;
    f.path.add( conjunction );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( conjunction ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( b ),
        .expected = opt< bool >{ false },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( !a ),
        .expected = opt< bool >{ false },
    } );
}

SYMSALA_TEST( queried_conjunctions )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const auto unknown = f.ctx.fresh( "unknown", f.ctx.bool_sort() );
    f.path.add( a );
    f.path.add( !b );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a && !b ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a && b ),
        .expected = opt< bool >{ false },
    } );
    SYMSALA_CHECK( !f.path.known_truth( a && unknown ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( unknown && b ),
        .expected = opt< bool >{ false },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a && f.ctx.TRUE ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a && f.ctx.FALSE ),
        .expected = opt< bool >{ false },
    } );
}

SYMSALA_TEST( recent_fact_bound )
{
    const std::array counts = { 7u, 8u, 9u, 64u };

    for_subtests( combinations( counts ),
        [ & ]( u32 count )
    {
        PathCondFixture f;

        const auto old = f.ctx.fresh( "old", f.ctx.bool_sort() );
        f.path.add( old );
        Expr recent;
        for ( u32 i = 0; i < count; ++i )
        {
            recent = f.ctx.fresh( "recent", f.ctx.bool_sort() );
            f.path.add( recent );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = f.path.known_truth( old ),
            .expected = count < 8 ? opt< bool >{ true } : opt< bool >{},
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.path.known_truth( recent ),
            .expected = opt< bool >{ true },
        } );
        f.path.add( old );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.path.constraints().size(),
            .expected = count + 1,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.path.known_truth( old ),
            .expected = count < 8 ? opt< bool >{ true } : opt< bool >{},
        } );
    } );
}

SYMSALA_TEST( stored_child_bound )
{
    PathCondFixture f;

    std::vector< Expr > facts;
    for ( u32 i = 0; i < 9; ++i )
        facts.push_back( f.ctx.fresh( "fact", f.ctx.bool_sort() ) );
    const auto conjunction = f.ctx.make( Expr::Op::And, facts );
    f.path.add( conjunction );

    SYMSALA_CHECK_EQUAL( {
        .actual = conjunction.child_count(),
        .expected = 9u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( facts[ 7 ] ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK( !f.path.known_truth( facts[ 8 ] ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( conjunction ),
        .expected = opt< bool >{ true },
    } );
}

SYMSALA_TEST( partial_proof_is_unknown )
{
    const std::array counts = { 8u, 9u, 32u };

    for_subtests( combinations( counts ),
        [ & ]( u32 count )
    {
        PathCondFixture f;

        std::vector< Expr > facts;
        for ( u32 i = 0; i < count; ++i )
            facts.push_back( f.ctx.fresh( "fact", f.ctx.bool_sort() ) );
        const auto known = f.ctx.make( Expr::Op::And, view< Expr >( facts.data(), 8 ) );
        f.path.add( known );
        const auto guard = f.ctx.make( Expr::Op::And, facts );

        SYMSALA_CHECK_EQUAL( {
            .actual = f.path.known_truth( guard ),
            .expected = count == 8 ? opt< bool >{ true } : opt< bool >{},
        } );
        if ( count > 8 )
        {
            facts[ 0 ] = !facts[ 0 ];
            SYMSALA_CHECK_EQUAL( {
                .actual = f.path.known_truth( f.ctx.make( Expr::Op::And, facts ) ),
                .expected = opt< bool >{ false },
            } );
        }
    } );
}

SYMSALA_TEST( no_deep_inference )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const auto c = f.ctx.fresh( "c", f.ctx.bool_sort() );
    f.path.add( ( a && b ) && c );

    SYMSALA_CHECK( !f.path.known_truth( a ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( c ),
        .expected = opt< bool >{ true },
    } );
    exec::PathCond disjunction;
    disjunction.add( a || b );
    SYMSALA_CHECK( !disjunction.known_truth( a ) );
    SYMSALA_CHECK( !disjunction.known_truth( b ) );
    exec::PathCond negation;
    negation.add( !( a && b ) );
    SYMSALA_CHECK( !negation.known_truth( !a ) );
    SYMSALA_CHECK( !negation.known_truth( !b ) );
    exec::PathCond separate;
    separate.add( a );
    separate.add( b );
    separate.add( c );
    SYMSALA_CHECK( !separate.known_truth( ( a && b ) && c ) );
    SYMSALA_CHECK( !separate.known_truth( a || c ) );
}

SYMSALA_TEST( known_truth_is_not_sat )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto value = f.ctx.fresh( "value", f.ctx.bv_sort( 8 ) );
    f.path.add( a );
    f.path.add( !a );
    f.path.add( a );
    SolverStatistics stats;
    exec::Queries queries( f.solvers, stats );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.constraints().size(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( !a ),
        .expected = opt< bool >{ true },
    } );
    const auto sat = queries.may_be_true( !a, f.path.constraints() );
    SYMSALA_CHECK( sat.has_value() );
    SYMSALA_CHECK( !sat.value() );
    SYMSALA_CHECK( queries.get_value( value, f.path.constraints() ).is_unsat() );
}

SYMSALA_TEST( truth_is_not_a_unique_model )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto value = f.ctx.fresh( "value", f.ctx.bv_sort( 8 ) );
    f.path.add( a );
    SolverStatistics stats;
    exec::Queries queries( f.solvers, stats );

    SYMSALA_CHECK_EQUAL( {
        .actual = f.path.known_truth( a ),
        .expected = opt< bool >{ true },
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = stats.queries,
        .expected = 0u,
    } );
    const auto model = queries.get_value( value, f.path.constraints() );
    SYMSALA_CHECK( model.has_value() );
    const auto unique = queries.must_be_true( value == model.value(), f.path.constraints() );
    SYMSALA_CHECK( unique.has_value() );
    SYMSALA_CHECK( !unique.value() );
}

SYMSALA_TEST( truth_validation )
{
    PathCondFixture f;

    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.known_truth( Expr{} ) );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.known_truth( f.ctx.bv_val( 1, 1 ) ) );
    f.path.add( f.ctx.TRUE );
    smt::Context other( smt::ProviderKind::Z3 );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        f.path.known_truth( other.terms().TRUE ) );
    SYMSALA_CHECK( f.path.constraints().empty() );
}

SYMSALA_TEST( owned_child_introspection )
{
    PathCondFixture f;

    const auto a = f.ctx.fresh( "a", f.ctx.bool_sort() );
    const auto b = f.ctx.fresh( "b", f.ctx.bool_sort() );
    const auto child = ( a && b ).child( 0 );

    SYMSALA_CHECK( child.identical( a ) );
    SYMSALA_CHECK_EQUAL( {
        .actual = ( a && b ).child_count(),
        .expected = 2u,
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = a.child_count(),
        .expected = 0u,
    } );
    SYMSALA_CHECK_THROWS_AS( exc::Error,
        ( a && b ).child( 2 ) );
}

} // namespace sala::sym::test
