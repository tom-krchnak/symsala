#pragma once

#include "smt_be/model.hpp"
#include "smt/error.hpp"
#include "smt_be/z3/utils.hpp"

#include <utility>


namespace sala::sym::smt
{

struct Z3_Model final : backend::Model
{
    explicit Z3_Model( z3::model model )
        : _model( std::move( model ) )
    {}

    ExprHandle eval( ExprHandle expr, bool completion ) const override
    {
        Z3_context c = _model.ctx();

        Z3_ast result = nullptr;
        if ( !Z3_model_eval( c, _model, ast( expr ), completion, &result ) || !result )
            throw BackendFailure( "z3 model evaluation did not produce a value" );

        try
        {
            _model.ctx().check_error();
        }
        catch ( z3::exception &e )
        {
            throw BackendFailure( e.what() );
        }

        Z3_inc_ref( c, result );
        return handle( result );
    }

private:

    z3::model _model;
};

} // namespace sala::sym::smt
