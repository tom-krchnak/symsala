#include "exec/exec.hpp"


namespace sala::sym::exec
{

void Executor::input( State &state, eval::Call &call, InputType type )
{
    const auto &function = _program.function( call.function );
    const auto ptr_bits = _memory.layout().ptr_bits;

    const bool valid_signature = function.is_external() && function.parameters().size() == 1
        && function.parameters()[ 0 ].num_bytes() == ptr_bits / 8
        && call.args.size() == 1 && call.args[ 0 ].is_bv()
        && call.args[ 0 ].width() == ptr_bits;
    if ( !valid_signature )
        throw UNSUPPORTED( "nondeterministic input signature" );

    const auto info = input_info( type, ptr_bits );
    Expr value;
    if ( _forced )
    {
        const auto index = state.inputs.size();
        if ( index >= _forced->inputs.size() )
            throw UNSUPPORTED( "forced input sequence exhausted" );

        const auto &next = _forced->inputs[ index ];
        const bool invalid_forced_input = next.type != type || next.width != info.width
            || next.width > 32 || next.high != 0 || next.low >= ( u64{ 1 } << next.width )
            || ( type == InputType::Bool && next.low > 1 );
        if ( invalid_forced_input )
            throw UNSUPPORTED( "forced input type or value" );

        value = _ctx.bv_val( next.low, info.width );
    }
    else
    {
        value = type == InputType::Bool
            ? zext( _ctx.fresh( "input", _ctx.bv_sort( 1 ) ), 7 )
            : _ctx.fresh( "input", _ctx.bv_sort( info.width ) );
    }

    state.inputs.push_back( InputEvent
    {
        .type = type,
        .width = info.width,
        .value = value,
        .location = state.frame().loc,
        .unsupported = info.replayable ? std::string{} : function.name()
    } );

    auto outcome = _memory.store( state, call.args[ 0 ], info.width / 8, value );
    for ( auto &outcome : outcome )
    {
        if ( outcome.result.has_value() )
            handle( *outcome.state, eval::Advance{} );
        else
        {
            fail( *outcome.state, std::move( outcome.result.error() ),
                std::move( outcome.guard ) );
        }
    }
}

} // namespace sala::sym::exec
