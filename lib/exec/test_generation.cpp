#include "exec/exec.hpp"
#include "exec/external/replay.hpp"
#include "mem/data.hpp"

namespace sala::sym::exec
{
namespace
{

constexpr u32 max_test_memory_bytes = 1U << 20;

std::vector< Expr > model_values( Queries &queries, view< Expr > terms,
    view< Expr > path, const char *unsat_reason )
{
    auto result = queries.get_values( terms, path );
    if ( result.is_failure() )
        throw EXEC_ERROR( "cannot extract testcase: ", result.failure().reason );
    if ( !result.has_value() )
        throw EXEC_ERROR( unsat_reason );

    return std::move( result.value() );
}

struct Range
{
    u64 address;
    u64 size;
};

std::vector< Range > replay_ranges( Queries &queries, const State &state,
    u32 bits, u32 byte_limit, std::vector< Expr > &path )
{
    auto &ctx = queries.expr_ctx();
    std::vector< Expr > terms, symbolic_sizes;
    u64 budget = byte_limit;
    bool needs_model = false;
    for ( const auto &event : state.inputs )
    {
        if ( !event.memory )
            continue;

        const auto size = event.memory->extent.simplify();
        const auto count = size.numeral_u64();
        if ( count )
        {
            if ( *count > budget )
                throw EXEC_ERROR( "nondet_memory testcase exceeds bulk byte limit: ", byte_limit );
            budget -= *count;
        }
        else
            symbolic_sizes.push_back( size );

        const auto address = count == 0 ? ctx.bv_zero( bits ) : event.memory->address.simplify();
        needs_model |= !count || !address.is_numeral();
        terms.push_back( address );
        terms.push_back( size );
    }

    if ( terms.empty() )
        return {};

    auto remaining = ctx.bv_val( budget, bits );
    for ( const auto &size : symbolic_sizes )
    {
        path.push_back( ule( size, remaining ) );
        remaining = remaining - size;
    }
    auto values = needs_model ? model_values( queries, terms, path,
        "no TestCoCa-representable inputs within the nondet_memory byte limit" ) : terms;

    std::vector< Range > ranges;
    for ( size_t i = 0; i < values.size(); i += 2 )
    {
        const auto base = values[ i ].numeral_u64();
        const auto size = values[ i + 1 ].numeral_u64();
        ASSERT( base && size, "model did not return a concrete memory range" );
        ranges.push_back( { *base, *size } );

        if ( *size && !terms[ i ].is_numeral() )
            path.push_back( terms[ i ] == values[ i ] );
        if ( !terms[ i + 1 ].is_numeral() )
            path.push_back( terms[ i + 1 ] == values[ i + 1 ] );
    }

    return ranges;
}

ConcreteInput concrete_input( InputType type, u32 bits, const Expr &value )
{
    const auto width = input_info( type, bits ).width;
    ASSERT( value.is_bv() && value.width() == width && value.is_numeral(),
        "model returned a testcase input with the wrong sort" );

    const auto low = width <= 64
        ? value.numeral_u64()
        : value.extract( 63, 0 ).simplify().numeral_u64();
    const auto high = width <= 64
        ? opt< u64 >{ 0 }
        : value.extract( width - 1, 64 ).simplify().numeral_u64();

    ASSERT( low && high, "model did not return a concrete testcase input" );
    return { type, width, *low, *high };
}

ConcreteTestCase extract_test( Queries &queries, const State &state, u32 bits, u32 byte_limit )
{
    auto &ctx = queries.expr_ctx();
    const auto covered_path = state.path_cond.constraints();
    std::vector< Expr > path( covered_path.begin(), covered_path.end() );

    for ( const auto &event : state.inputs )
    {
        if ( event.memory || event.is_opaque_result() )
            continue;
        if ( !event.unsupported.empty() )
            throw EXEC_ERROR( "testcase cannot replay ", event.unsupported );
        if ( !event.type || !input_info( *event.type, bits ).replayable )
            throw EXEC_ERROR( "testcase contains a non-replayable input effect" );

        if ( const auto nan = replay_nan_bits( *event.type ) )
        {
            const auto sort = event.width == 32 ? ctx.fp_sort( 8, 24 ) : ctx.fp_sort( 11, 53 );
            path.push_back( !fp_is_nan( fp_from_bits( event.value, sort ) )
                || event.value == ctx.bv_val( *nan, event.width ) );
        }
    }

    const bool constrained_fp = path.size() != covered_path.size();
    const auto ranges = replay_ranges( queries, state, bits, byte_limit, path );
    auto range = ranges.begin();

    std::vector< InputType > types;
    std::vector< Expr > terms;

    for ( const auto &event : state.inputs )
    {
        if ( event.is_opaque_result() )
        {
            if ( !opaque_result_independent( ctx, queries, path, event.value ) )
                throw EXEC_ERROR( "testcase cannot replay ", event.unsupported );
        }
        else if ( event.memory )
        {
            const auto [address, size] = *range++;
            const auto &storage = mem::memory_data( event.memory->snapshot ).storage;
            for ( u64 i = 0; i < size; ++i )
            {
                types.push_back( InputType::UChar );
                terms.push_back( storage.read( address + i ).value );
            }
        }
        else
        {
            types.push_back( *event.type );
            terms.push_back( event.value );
        }
    }

    const auto values = model_values( queries, terms, path, constrained_fp
        ? "no TestCoCa-representable floating-point inputs on the covered path"
        : "no replayable input model for the covered path" );
    ASSERT( values.size() == types.size(), "model returned the wrong number of testcase inputs" );

    ConcreteTestCase test;
    test.inputs.reserve( types.size() );
    for ( size_t i = 0; i < types.size(); ++i )
        test.inputs.push_back( concrete_input( types[ i ], bits, values[ i ] ) );

    return test;
}

} // namespace

void Executor::generate_test( const State &state )
{
    try
    {
        auto test = extract_test( _queries, state, _memory.layout().ptr_bits,
            max_test_memory_bytes );
        auto &generated = _analysis.generated( std::move( test ) );
        _analysis.published( _output->publish( generated.concrete ) );
    }
    catch ( const std::exception &error )
    {
        _analysis.generation_failed( error.what() );
        throw;
    }
}

} // namespace sala::sym::exec
