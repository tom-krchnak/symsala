#include "core/error.hpp"
#include "exec/external/scan.hpp"


namespace sala::sym::exec
{

namespace
{

Expr decimal_width( const Expr &value )
{
    auto &ctx = value.ctx();
    const auto negative = slt( value, ctx.bv_zero( 32 ) );
    const auto magnitude = ite( negative, ctx.bv_zero( 32 ) - value, value );

    auto digits = ctx.bv_one( 32 );
    for ( u64 power = 10; power <= 1000000000; power *= 10 )
    {
        digits = digits + ite( uge( magnitude, ctx.bv_val( power, 32 ) ),
            ctx.bv_one( 32 ), ctx.bv_zero( 32 ) );
    }

    return digits + ite( negative, ctx.bv_one( 32 ), ctx.bv_zero( 32 ) );
}

} // namespace

void Executor::output_count( State &state, const Expr &amount )
{
    auto &count = state.external->print_scan().count;
    const auto limit = _ctx.bv_val( 2147483648u, 32 );
    const auto sum = count + amount;

    count = ite( uge( sum, limit ), limit, sum ).simplify();
}

void Executor::output_finish( State &state )
{
    if ( state.external->print_scan().kind == PrintKind::Puts )
    {
        const auto choice = _ctx.fresh( "puts_result", _ctx.bv_sort( 31 ) );
        state.inputs.push_back( InputEvent
        {
            .type = {},
            .width = 0,
            .value = choice,
            .location = state.frame().loc,
            .replay_if_unobserved = true,
            .unsupported = "implementation-dependent puts return value"
        } );

        return scan_finish( state, 4, zext( choice, 1 ) );
    }

    const auto count = state.external->print_scan().count;
    scan_branch( state, ule( count, _ctx.bv_val( 2147483647u, 32 ) ),
        [ & ]( State &overflow )
        {
            throw UNSUPPORTED( "printf character count exceeds INT_MAX" );
        },
        [ & ]( State &done ) { scan_finish( done, 4, count ); } );
}

void Executor::output_string( State &state )
{
    const auto &scan = state.external->print_scan();
    const bool puts = scan.kind == PrintKind::Puts;
    const auto source = puts
        ? scan.text
        : scan.arguments.at( scan.next_argument - 1 );
    const auto offset = scan.string_offset;

    scan_load( state, source, offset,
        [ & ]( State &reading, const Expr &byte )
    {
        scan_branch( reading, byte == _ctx.bv_zero( 8 ),
            [ & ]( State &next )
            {
                auto &offset = next.external->print_scan().string_offset;
                if ( offset == _memory.layout().max() )
                {
                    return fail( next, mem::OutOfBounds( "unterminated output"
                       " string wraps the address space" ), _ctx.TRUE );
                }

                ++offset;
                if ( !puts )
                    output_count( next, _ctx.bv_one( 32 ) );

                State *successors[] = { &next };
                update_search( next, successors );
            },
            [ & ]( State &done )
            {
                if ( puts )
                    return output_finish( done );

                done.external->print_scan().phase = PrintPhase::Format;
                done.external->print_scan().string_offset = 0;

                State *successors[] = { &done };
                update_search( done, successors );
            } );
    } );
}

void Executor::output_integer_argument( State &state )
{
    auto &print = state.external->print_scan();
    const bool valid_argument = print.next_argument < print.arguments.size()
        && print.arguments[ print.next_argument ].is_bv()
        && print.arguments[ print.next_argument ].width() == 32;
    if ( !valid_argument )
        throw UNSUPPORTED( "printf %d/%i requires a promoted 32-bit int" );

    const auto value = print.arguments[ print.next_argument++ ];
    print.phase = PrintPhase::Format;

    output_count( state, decimal_width( value ) );
    scan_next( state );
}

void Executor::output_string_argument( State &state )
{
    auto &print = state.external->print_scan();
    if ( print.next_argument >= print.arguments.size() )
        throw UNSUPPORTED( "printf invalid argument" );

    const auto &next_arg = print.arguments[ print.next_argument ];
    if ( !next_arg.is_bv() || next_arg.width() != _memory.layout().ptr_bits )
        throw UNSUPPORTED( "printf %s requires a pointer argument" );

    ++print.next_argument;
    print.string_offset = 0;
    print.phase = PrintPhase::String;

    scan_next( state );
}

void Executor::output_argument_conversion( State &state, const Expr &byte )
{
    const auto decimal = byte == _ctx.bv_val( 'd', 8 )
        || byte == _ctx.bv_val( 'i', 8 );

    scan_branch( state, decimal,
        [ & ]( State &other )
        {
            scan_branch( other, byte == _ctx.bv_val( 's', 8 ),
                []( State & )
                {
                    throw UNSUPPORTED( "unsupported or malformed printf conversion" );
                },
                [ & ]( State &string ) { output_string_argument( string ); } );
        },
        [ & ]( State &integer ) { output_integer_argument( integer ); } );
}

void Executor::output_conversion( State &state, const Expr &byte )
{
    scan_branch( state, byte == _ctx.bv_val( '%', 8 ),
        [ & ]( State &conversion )
        {
            output_argument_conversion( conversion, byte );
        },
        [ & ]( State &percent )
        {
            percent.external->print_scan().phase = PrintPhase::Format;
            output_count( percent, _ctx.bv_one( 32 ) );
            scan_next( percent );
        } );
}

void Executor::output_step( State &state )
{
    const auto &scan = state.external->print_scan();
    if ( scan.kind == PrintKind::Puts || scan.phase == PrintPhase::String )
        return output_string( state );

    const auto text = scan.text;
    const auto offset = scan.offset;

    scan_load( state, text, offset,
        [ & ]( State &reading, const Expr &byte )
    {
        if ( reading.external->print_scan().phase == PrintPhase::Conversion )
            return output_conversion( reading, byte );

        scan_branch( reading, byte == _ctx.bv_zero( 8 ),
            [ & ]( State &nonzero )
            {
                scan_branch( nonzero, byte == _ctx.bv_val( '%', 8 ),
                    [ & ]( State &literal )
                    {
                        output_count( literal, _ctx.bv_one( 32 ) );
                        scan_next( literal );
                    },
                    [ & ]( State &percent )
                    {
                        percent.external->print_scan().phase = PrintPhase::Conversion;
                        scan_next( percent );
                    } );
            },
            [ & ]( State &done ) { output_finish( done ); } );
    } );
}

} // namespace sala::sym::exec
