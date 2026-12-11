#include "exec/external/call_model.hpp"
#include "exec/external/fpclass.hpp"

#include <array>
#include <string_view>
#include <utility>


namespace sala::sym::exec::external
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

void CallEvaluator::pointer_result( MemoryOutcomes< Expr > outcomes,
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
            finish( _memory.store( *outcome.state, destination,
                _memory.layout().ptr_bits / 8, outcome.result.value() ) );
        } );
    }
}

void CallEvaluator::fail( State &state, Terminal::Error error, Expr guard )
{
    _outcomes.push_back( { &state,
        eval::GuardedError{ std::move( error ), std::move( guard ) } } );
}

void CallEvaluator::finish( MemoryOutcomes< Unit > outcomes )
{
    for ( auto &outcome : outcomes )
    {
        if ( outcome.result.has_value() )
            _outcomes.push_back( { outcome.state, eval::Advance{} } );
        else
        {
            fail( *outcome.state, std::move( outcome.result.error() ),
                std::move( outcome.guard ) );
        }
    }
}

CallOutcomes call( State &state, const sala::Function &function,
    eval::Call &call, MemoryAccess &memory, InputPolicy inputs )
{
    return CallEvaluator( memory, inputs ).evaluate( state, function, call );
}

CallOutcomes CallEvaluator::evaluate( State &state,
    const sala::Function &function, eval::Call &call )
{
    ASSERT( state.status() == State::Status::Running );
    ASSERT( function.is_external() );

    attempt( state, [ & ] { dispatch( state, function, call ); } );
    return std::move( _outcomes );
}

void CallEvaluator::dispatch( State &state,
    const sala::Function &function, eval::Call &call )
{
    const auto &name = function.name();

    if ( name == "abort" || name == "__assert_fail" || name == "exit" )
    {
        if ( name == "exit" )
            _outcomes.push_back( { &state, Complete{} } );
        else
            _outcomes.push_back( { &state, Abort{} } );

        return;
    }

    if ( name == "__llvm_intrinsic__is_fpclass_32"
        || name == "__llvm_intrinsic__is_fpclass_64" )
    {
        const auto width = name == "__llvm_intrinsic__is_fpclass_32" ? 32u : 64u;
        const std::array widths{ _memory.layout().ptr_bits, width, 32u };
        check_arguments( function, call, widths );

        const auto mask = call.args[ 2 ].numeral_u64();
        if ( !mask || *mask > 0x3ff )
            throw UNSUPPORTED( name, " requires a constant 10-bit class mask" );

        const auto value = floating_class( call.args[ 1 ], *mask );
        return finish( _memory.store( state, call.args[ 0 ], 1, value ) );
    }

    if ( name == "calloc" || name == "realloc" )
    {
        const auto bits = _memory.layout().ptr_bits;
        check_pointer_arguments( function, call, bits, 3 );

        if ( name == "realloc" )
        {
            return pointer_result( _memory.reallocate(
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

        return pointer_result( _memory.allocate_heap( state,
            request, overflow ), call.args[ 0 ] );
    }

    if ( name == "puts" || name == "printf" )
    {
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

        _outcomes.push_back( { &state,
            StartOperation{ ExternalOperation( std::move( scan ) ) } } );
        return;
    }

    if ( name == "strcpy" || name == "strncpy" )
    {
        const auto bits = _memory.layout().ptr_bits;
        const bool bounded = name == "strncpy";
        check_pointer_arguments( function, call, bits, bounded ? 4 : 3 );

        CopyScan scan
        {
            .kind = bounded ? CopyKind::Strncpy : CopyKind::Strcpy,
            .destination = call.args[ 0 ],
            .target = call.args[ 1 ],
            .source = call.args[ 2 ]
        };

        if ( bounded )
            scan.length = call.args[ 3 ];

        _outcomes.push_back( { &state,
            StartOperation{ ExternalOperation( std::move( scan ) ) } } );

        return;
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

        check_arguments( function, call, widths );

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

        _outcomes.push_back( { &state,
            StartOperation{ ExternalOperation( std::move( scan ) ) } } );

        return;
    }

    if ( name == "__VERIFIER_nondet_memory" )
    {
        check_pointer_arguments( function, call, _memory.layout().ptr_bits, 2 );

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
                    _inputs.retain_memory ? outcome.state->mem : mem::State{} ),
            } );

            _outcomes.push_back( { outcome.state, eval::Advance{} } );
        }

        return;
    }

    if ( const auto type = nondeterministic_type( name ) )
        return input( state, function, call, *type );

    throw UNSUPPORTED( "function call: ", name );
}

} // namespace sala::sym::exec::external
