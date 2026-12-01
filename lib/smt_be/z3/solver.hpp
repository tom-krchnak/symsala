#pragma once

#include "core/error.hpp"
#include "core/experiments.hpp"
#include "smt_be/solver.hpp"
#include "smt_be/types.hpp"
#include "smt_be/z3/division_seed.hpp"
#include "smt_be/z3/model.hpp"
#include "smt_be/z3/utils.hpp"

#include <optional>


namespace sala::sym::smt
{

struct Z3_Solver final : backend::Solver
{
    Z3_Solver( z3::context &context )
        : _solver( create_solver( context ) )
    {}

    void reset() override
    {
        try
        {
            _solver.reset();
            _seed_model.reset();
            _status = SolverStatus::UNKNOWN;
        }
        catch ( z3::exception &e )
        {
            throw BackendFailure( e.what() );
        }
    }

    void add( ExprHandle assertion ) override
    {
        try
        {
            _solver.add( z3::expr( _solver.ctx(), ast( assertion ) ) );
            _seed_model.reset();
            _status = SolverStatus::UNKNOWN;
        }
        catch ( z3::exception &e )
        {
            throw BackendFailure( e.what() );
        }
    }

    void prepare_model_terms( view< ExprHandle > ) override {}

    bool supports_assumptions() const override { return true; }

    SolverStatus check_assuming( ExprHandle assertion ) override
    {
        return check_impl( &assertion );
    }

    SolverStatus check() override { return check_impl( nullptr ); }

    SolverStatus check_impl( const ExprHandle *assertion )
    {
        try
        {
            z3::expr_vector assumptions( _solver.ctx() );
            if ( assertion )
                assumptions.push_back( z3::expr( _solver.ctx(), ast( *assertion ) ) );

            _seed_model.reset();
            if constexpr ( experiments::division_seeds )
            {
                auto formulas = _solver.assertions();
                if ( assertion )
                    formulas.push_back( assumptions[ 0 ] );

                _seed_model = division_seed_model( formulas );
                if ( _seed_model )
                    return _status = SolverStatus::SAT;
            }

            switch ( assertion ? _solver.check( assumptions ) : _solver.check() )
            {
                case z3::sat:       _status = SolverStatus::SAT;     break;
                case z3::unsat:     _status = SolverStatus::UNSAT;   break;
                case z3::unknown:   _status = SolverStatus::UNKNOWN; break;
                default:            UNREACHABLE();
            }

            return _status;
        }
        catch ( z3::exception &e )
        {
            throw BackendFailure( e.what() );
        }
    }

    std::string reason_unknown() const override
    {
        if ( _status != SolverStatus::UNKNOWN )
            return {};

        try
        {
            return _solver.reason_unknown();
        }
        catch ( z3::exception &e )
        {
            throw BackendFailure( e.what() );
        }
    }

    ptr< backend::Model > model() const override
    {
        ASSERT( _status == SolverStatus::SAT );

        try
        {
            return make_ptr< Z3_Model >(
                _seed_model ? *_seed_model : _solver.get_model() );
        }
        catch ( z3::exception &e )
        {
            throw BackendFailure( e.what() );
        }
    }

private:

    z3::solver _solver;
    std::optional< z3::model > _seed_model;
    SolverStatus _status = SolverStatus::UNKNOWN;


    static z3::solver create_solver( z3::context &context )
    {
        auto base = z3::tactic( context, "default" );

        auto simplify = z3::tactic( context, "ctx-simplify" );
        z3::params params( context );
        params.set( "max_steps", 100000u );

        return ( z3::with( simplify, params ) & base ).mk_solver();
    }
};

} // namespace sala::sym::smt
