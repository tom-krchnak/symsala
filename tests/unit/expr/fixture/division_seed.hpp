#pragma once

#include "framework.hpp"
#include "smt_be/z3/division_seed.hpp"
#include "smt_be/z3/solver.hpp"


namespace sala::sym::test
{

struct DivisionSeedFixture
{
    explicit DivisionSeedFixture( u32 bits )
        : x( ctx.bv_const( "x", bits ) ), bits( bits )
    {}

    z3::expr condition( bool division = true )
    {
        return division ? x / ctx.bv_val( 1, bits ) == x : x == x;
    }

    z3::expr wide( u32 count, bool division = true )
    {
        const auto term = condition( division );
        z3::expr_vector children( ctx );
        for ( u32 i = 0; i < count; ++i )
            children.push_back( term );

        return z3::mk_and( children );
    }

    z3::expr shared_chain( u32 depth )
    {
        auto value = x;
        for ( u32 i = 0; i < depth; ++i )
            value = value + value;
        return value / ctx.bv_val( 1, bits ) == value;
    }

    z3::expr many_variables( u32 count )
    {
        z3::expr_vector children( ctx );
        for ( u32 i = 0; i < count; ++i )
        {
            const auto name = "v" + std::to_string( i );
            const auto variable = ctx.bv_const( name.c_str(), bits );
            children.push_back( variable == ctx.bv_val( 0, bits ) );
            if ( i == 0 )
                children.push_back( variable / ctx.bv_val( 1, bits ) == variable );
        }

        return z3::mk_and( children );
    }

    z3::expr_vector assertions( const z3::expr &term, u32 count = 1 )
    {
        z3::expr_vector result( ctx );
        for ( u32 i = 0; i < count; ++i )
            result.push_back( term );

        return result;
    }

    void check_seed( const z3::expr_vector &terms, bool expected )
    {
        const auto model = smt::division_seed_model( terms );
        SYMSALA_CHECK_EQUAL( {
            .actual = model.has_value(),
            .expected = expected
        } );

        if ( model )
        {
            for ( const auto &term : terms )
                SYMSALA_CHECK( model->eval( term, true ).simplify().is_true() );
        }
    }

    z3::expr evaluate( const smt::backend::Model &model, const z3::expr &term )
    {
        const auto owned = model.eval( smt::handle( term ), true );
        z3::expr result( ctx, smt::ast( owned ) );
        Z3_dec_ref( ctx, smt::ast( owned ) );

        return result;
    }

    z3::context ctx;
    z3::expr x;
    u32 bits;
};

} // namespace sala::sym::test
