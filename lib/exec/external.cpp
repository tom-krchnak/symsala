#include "exec/exec.hpp"

#include <string_view>
#include <utility>


namespace sala::sym::exec
{

static opt< InputType > nondeterministic_type( std::string_view name )
{
    constexpr std::string_view prefix = "__VERIFIER_nondet_";
    if ( !name.starts_with( prefix ) )
        return {};

    const auto suffix = name.substr( prefix.size() );
    constexpr std::pair< std::string_view, InputType > types[] = {
        { "int", InputType::Int },
        { "uint", InputType::UInt },
        { "u32", InputType::UInt },
        { "char", InputType::Char },
        { "uchar", InputType::UChar },
        { "bool", InputType::Bool },
        { "short", InputType::Short },
        { "ushort", InputType::UShort },
        { "long", InputType::Long },
        { "ulong", InputType::ULong },
        { "size_t", InputType::SizeT },
        { "ulonglong", InputType::ULongLong },
        { "uint128", InputType::UInt128 },
        { "float", InputType::Float },
        { "double", InputType::Double },
    };

    for ( const auto &[kind, type] : types )
    {
        if ( suffix == kind )
            return type;
    }

    return {};
}

static void check_pointer_arguments( const sala::Function &function,
    const eval::Call &call, u32 bits, u32 count )
{
    bool valid = function.parameters().size() == count && call.args.size() == count;
    if ( valid )
    {
        for ( u32 i = 0; i < count; ++i )
        {
            valid = valid && function.parameters()[ i ].num_bytes() == bits / 8
                && call.args[ i ].is_bv() && call.args[ i ].width() == bits;
        }
    }

    if ( !valid )
        throw UNSUPPORTED( function.name(), " signature" );
}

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

    if ( name == "calloc" || name == "realloc" )
    {
        const auto &function = _program.function( call.function );
        const auto bits = _memory.layout().ptr_bits;
        check_pointer_arguments( function, call, bits, 3 );

        if ( name == "realloc" )
        {
            return external_pointer_result(
                _memory.reallocate( state, call.args[ 1 ], call.args[ 2 ] ), call.args[ 0 ] );
        }

        const auto product = zext( call.args[ 1 ], bits ) * zext( call.args[ 2 ], bits );
        const auto overflow = ugt( product, _ctx.bv_val( _memory.layout().max(), 2 * bits ) );
        const auto extent = product.extract( bits - 1, 0 ).simplify();

        mem::AllocRequest request
        {
            .size = extent,
            .contents = mem::InitialContents::Zero
        };

        return external_pointer_result( _memory.allocate_heap( state,
            request, overflow ), call.args[ 0 ] );
    }

    if ( name == "memcmp" )
    {
        check_pointer_arguments( _program.function( call.function ), call,
            _memory.layout().ptr_bits, 4 );

        state.comparison = CompareScan{
            .destination = call.args[ 0 ],
            .left = call.args[ 1 ],
            .right = call.args[ 2 ],
            .length = call.args[ 3 ],
            .result = _ctx.bv_zero( 32 ),
        };

        State *successors[] = { &state };
        update_search( state, successors );

        return;
    }

    if ( name == "__VERIFIER_nondet_memory" )
    {
        check_pointer_arguments( _program.function( call.function ), call,
            _memory.layout().ptr_bits, 2 );

        auto step = _memory.symbolize( state, call.args[ 0 ], call.args[ 1 ] );
        for ( auto &outcome : step )
        {
            if ( !outcome.result.has_value() )
            {
                fail( *outcome.state, std::move( outcome.result.error() ),
                    std::move( outcome.guard ) );
                continue;
            }

            outcome.state->inputs.push_back( InputEvent
            {
                .type = {},
                .width = 0,
                .value = {},
                .location = outcome.state->frame().loc,
                .unsupported = name,
            } );

            handle( *outcome.state, eval::Advance{} );
        }

        return;
    }

    if ( const auto type = nondeterministic_type( name ) )
        return input( state, call, *type );

    throw UNSUPPORTED( "function call: ", name );
}

} // namespace sala::sym::exec
