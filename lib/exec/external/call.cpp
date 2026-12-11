#include "exec/exec.hpp"
#include "exec/external/fpclass.hpp"

#include <array>
#include <limits>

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

static void check_arguments( const sala::Function &function,
    const eval::Call &call, view< u32 > widths )
{
    bool valid = function.parameters().size() == widths.size()
        && call.args.size() == widths.size();

    if ( valid )
    {
        for ( u32 i = 0; i < widths.size(); ++i )
        {
            valid = valid && function.parameters()[ i ].num_bytes() == widths[ i ] / 8
                && call.args[ i ].is_bv() && call.args[ i ].width() == widths[ i ];
        }
    }

    if ( !valid )
        throw UNSUPPORTED( function.name(), " signature" );
}

static void check_pointer_arguments( const sala::Function &function,
    const eval::Call &call, u32 bits, u32 count )
{
    const std::vector< u32 > widths( count, bits );
    check_arguments( function, call, widths );
}

static opt< StringKind > string_kind( std::string_view name )
{
    constexpr std::pair< std::string_view, StringKind > kinds[] =
    {
        { "memcmp", StringKind::Memcmp },
        { "strlen", StringKind::Strlen },
        { "strchr", StringKind::Strchr },
        { "strrchr", StringKind::Strrchr },
        { "strcmp", StringKind::Strcmp },
        { "strncmp", StringKind::Strncmp },
        { "strstr", StringKind::Strstr },
    };

    for ( const auto &[label, kind] : kinds )
    {
        if ( name == label )
            return kind;
    }

    return {};
}

void Executor::external_pointer_result( MemoryOutcomes< Expr > outcomes,
    const Expr &destination )
{
    for ( auto &outcome : outcomes )
    {
        if ( !outcome.result.has_value() )
        {
            fail( *outcome.state, std::move( outcome.result.error() ),
                std::move( outcome.guard ) );
            continue;
        }

        attempt( *outcome.state, [ & ]
        {
            for ( auto &stored : _memory.store( *outcome.state, destination,
                    _memory.layout().ptr_bits / 8, outcome.result.value() ) )
            {
                if ( stored.result.has_value() )
                    handle( *stored.state, eval::Advance{} );
                else
                {
                    fail( *stored.state, std::move( stored.result.error() ),
                        std::move( stored.guard ) );
                }
            }
        } );
    }
}

void Executor::external_start( State &state, ExternalOperation operation )
{
    state.external.emplace( std::move( operation ) );

    State *successors[] = { &state };
    update_search( state, successors );
}

void Executor::external_step( State &state )
{
    ASSERT( state.external.has_value() );
    ASSERT( state.depth != std::numeric_limits< u64 >::max() );

    ++state.depth;
    if constexpr ( Statistics::enabled )
        ++_stats.eval.instructions;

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

    if ( name == "__llvm_intrinsic__is_fpclass_32"
        || name == "__llvm_intrinsic__is_fpclass_64" )
    {
        const auto width = name == "__llvm_intrinsic__is_fpclass_32" ? 32u : 64u;
        const std::array widths{ _memory.layout().ptr_bits, width, 32u };
        check_arguments( _program.function( call.function ), call, widths );

        const auto mask = call.args[ 2 ].numeral_u64();
        if ( !mask || *mask > 0x3ff )
            throw UNSUPPORTED( name, " requires a constant 10-bit class mask" );

        const auto value = floating_class( call.args[ 1 ], *mask );
        for ( auto &outcome : _memory.store( state, call.args[ 0 ], 1, value ) )
        {
            if ( outcome.result.has_value() )
                handle( *outcome.state, eval::Advance{} );
            else
            {
                fail( *outcome.state, std::move( outcome.result.error() ),
                    std::move( outcome.guard ) );
            }
        }

        return;
    }

    if ( name == "calloc" || name == "realloc" )
    {
        const auto &function = _program.function( call.function );
        const auto bits = _memory.layout().ptr_bits;
        check_pointer_arguments( function, call, bits, 3 );

        if ( name == "realloc" )
        {
            return external_pointer_result( _memory.reallocate(
                state, call.args[ 1 ], call.args[ 2 ] ), call.args[ 0 ] );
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

    if ( name == "puts" || name == "printf" )
    {
        const auto &function = _program.function( call.function );
        const auto bits = _memory.layout().ptr_bits;
        const bool valid_signature = function.parameters().size() == 2
            && function.parameters()[ 0 ].num_bytes() == bits / 8
            && function.parameters()[ 1 ].num_bytes() == bits / 8
            && call.args.size() >= 2 && call.args[ 0 ].is_bv()
            && call.args[ 0 ].width() == bits && call.args[ 1 ].is_bv()
            && call.args[ 1 ].width() == bits
            && ( name == "printf" || call.args.size() == 2 );
        if ( !valid_signature )
            throw UNSUPPORTED( name, " signature" );

        PrintScan scan
        {
            .kind = name == "puts" ? PrintKind::Puts : PrintKind::Printf,
            .destination = call.args[ 0 ],
            .text = call.args[ 1 ],
            .count = _ctx.bv_zero( 32 ),
            .arguments = std::move( call.args )
        };

        return external_start( state, ExternalOperation( std::move( scan ) ) );
    }

    if ( name == "strcpy" || name == "strncpy" )
    {
        const auto bits = _memory.layout().ptr_bits;
        const bool bounded = name == "strncpy";
        check_pointer_arguments( _program.function( call.function ),
            call, bits, bounded ? 4 : 3 );

        CopyScan scan
        {
            .kind = bounded ? CopyKind::Strncpy : CopyKind::Strcpy,
            .destination = call.args[ 0 ],
            .target = call.args[ 1 ],
            .source = call.args[ 2 ]
        };

        if ( bounded )
            scan.length = call.args[ 3 ];

        return external_start( state, ExternalOperation( std::move( scan ) ) );
    }

    if ( const auto kind = string_kind( name ) )
    {
        const auto bits = _memory.layout().ptr_bits;
        const bool character = *kind == StringKind::Strchr
            || *kind == StringKind::Strrchr;
        const bool bounded = *kind == StringKind::Memcmp
            || *kind == StringKind::Strncmp;
        const bool comparison = *kind == StringKind::Memcmp
            || *kind == StringKind::Strcmp || *kind == StringKind::Strncmp;

        const auto width_count = *kind == StringKind::Strlen
            ? 2 : bounded ? 4 : 3;
        std::vector< u32 > widths( width_count, bits );

        if ( character )
            widths[ 2 ] = 32;

        check_arguments( _program.function( call.function ), call, widths );

        StringScan scan
        {
            .kind = *kind,
            .destination = call.args[ 0 ],
            .left = call.args[ 1 ],
            .result = _ctx.bv_zero( comparison ? 32 : bits ),
        };

        if ( character )
            scan.character = call.args[ 2 ].extract( 7, 0 );
        else if ( *kind != StringKind::Strlen )
            scan.right = call.args[ 2 ];

        if ( bounded )
            scan.length = call.args[ 3 ];

        return external_start( state, ExternalOperation( std::move( scan ) ) );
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
                .memory = make_ref< MemoryInput >( call.args[ 0 ], call.args[ 1 ],
                    _analysis.generation().requested ? outcome.state->mem : mem::State{} ),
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
