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

    if ( const auto type = nondeterministic_type( name ) )
        return input( state, call, *type );

    throw UNSUPPORTED( "function call: ", name );
}

} // namespace sala::sym::exec
