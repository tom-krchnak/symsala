#include "exec/exec.hpp"


namespace sala::sym::exec
{

void Executor::external_call( State &state, eval::Call &call )
{
    const auto &name = _program.function( call.function ).name();

    if ( name == "abort" || name == "__assert_fail" || name == "exit" )
    {
        const auto status = name == "exit"
            ? State::Status::Completed
            : State::Status::Aborted;

        _states.set_status( state, status );
        update_search( state, {} );

        return;
    }

    if ( name == "__VERIFIER_nondet_int" )
        return input( state, call, InputType::Int );
    if ( name == "__VERIFIER_nondet_uint" )
        return input( state, call, InputType::UInt );

    throw UNSUPPORTED( "function call: ", name );
}

} // namespace sala::sym::exec
