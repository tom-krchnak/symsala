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
        bool valid = function.parameters().size() == 3 && call.args.size() == 3;
        if ( valid )
        {
            for ( u32 i = 0; i < 3; ++i )
            {
                valid = valid && function.parameters()[ i ].num_bytes() == bits / 8
                    && call.args[ i ].is_bv() && call.args[ i ].width() == bits;
            }
        }

        if ( !valid )
            throw UNSUPPORTED( name, " signature" );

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

    if ( const auto type = nondeterministic_type( name ) )
        return input( state, call, *type );

    throw UNSUPPORTED( "function call: ", name );
}

} // namespace sala::sym::exec
