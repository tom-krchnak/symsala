#include "exec/external/scan.hpp"


namespace sala::sym::exec::external
{

eval::Outcomes step( State &state, MemoryAccess &memory,
    StateManager &states, Queries &queries )
{
    return Stepper( memory, states, queries ).step( state );
}

eval::Outcomes Stepper::step( State &state )
{
    ASSERT( state.external.has_value() );
    ASSERT( state.status() == State::Status::Running );

    attempt( state, [ & ] { dispatch( state ); } );
    return std::move( _outcomes );
}

void Stepper::resume( State &state )
{
    _outcomes.push_back( { &state, eval::Continue{} } );
}

void Stepper::fail( State &state, Terminal::Error error, Expr guard )
{
    _outcomes.push_back( { &state,
        eval::GuardedError{ std::move( error ), std::move( guard ) } } );
}

void Stepper::dispatch( State &state )
{
    if ( state.external->is_copy() )
        return copy_step( state );
    if ( state.external->is_print() )
        return output_step( state );

    switch ( state.external->string_scan().kind )
    {
        case StringKind::Memcmp:
        case StringKind::Strcmp:
        case StringKind::Strncmp:
            return compare_step( state );
        case StringKind::Strlen:
        case StringKind::Strchr:
        case StringKind::Strrchr:
            return string_step( state );
        case StringKind::Strstr:
            return substring_step( state );
    }

    UNREACHABLE();
}

} // namespace sala::sym::exec::external
