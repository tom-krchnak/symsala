#include "fixture/helpers.hpp"
#include "fixture/simplify_cache.hpp"
#include "smt/error.hpp"

#include <utility>
#include <vector>


namespace sala::sym::test
{

SYMSALA_TEST( default_rewrites_match_z3 )
{
    SimplifyCacheFixture f;
    const auto x = f.ctx.bv_const( "x", 33 );
    const auto b = f.ctx.bool_const( "b" );
    const auto a = f.ctx.constant( "a", f.ctx.array_sort( x.get_sort(), x.get_sort() ) );

    f.check_rewrite( x + 0 );
    f.check_rewrite( b && !b );
    f.check_rewrite( z3::ite( b, x, x ) );
    f.check_rewrite( z3::select( z3::store( a, x, x ), x ) );
}

SYMSALA_TEST( colliding_live_keys_do_not_alias )
{
    SimplifyCacheFixture f;
    const auto x = f.ctx.bv_const( "x", 16 );
    std::vector< z3::expr > keys;

    for ( unsigned i = 0; i <= 4'096; ++i )
    {
        keys.push_back( ( x + f.ctx.bv_val( i, 16 ) ) ^ 0 );
        f.check_rewrite( keys.back() );
    }

    for ( const auto &key : keys )
        f.check_rewrite( key );
}

SYMSALA_TEST( cache_owns_key_and_result )
{
    SimplifyCacheFixture f;
    const auto x = f.ctx.bv_const( "x", 8 );
    const auto y = f.ctx.bv_const( "y", 8 );
    const auto make_key = [ & ] { return z3::concat( x, y ).extract( 11, 4 ); };
    const auto [ key_id, result_id ] = [ & ]
    {
        const auto key = make_key();
        return std::pair{ key.id(), f.cache.rewrite( key ).id() };
    }();

    std::vector< z3::expr > other_terms;
    for ( unsigned i = 0; i < 128; ++i )
        other_terms.push_back( x ^ f.ctx.bv_val( i, 8 ) );

    const auto key = make_key();
    SYMSALA_CHECK_EQUAL( {
        .actual = key.id(),
        .expected = key_id
    } );
    SYMSALA_CHECK_EQUAL( {
        .actual = f.cache.rewrite( key ).id(),
        .expected = result_id
    } );
}

SYMSALA_TEST( step_limited_rewrite_bypasses_warm_default_cache )
{
    ExprHelpersFixture f;
    const auto x = f.symbolic();
    auto term = x;
    for ( unsigned i = 0; i < 32; ++i )
        term = f.ctx.make( Expr::Op::Add, term, f.bv( 0 ) );

    SYMSALA_CHECK_THROWS_AS( smt::BackendFailure, term.simplify( 1 ) );
    SYMSALA_CHECK( term.simplify().identical( x ) );
    SYMSALA_CHECK_THROWS_AS( smt::BackendFailure, term.simplify( 1 ) );
    SYMSALA_CHECK( term.simplify().identical( x ) );
}

} // namespace sala::sym::test
