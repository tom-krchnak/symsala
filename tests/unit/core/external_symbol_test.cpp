#include "core/fixture/external_symbol.hpp"
#include "fixture/combinations.hpp"

#include <string>


namespace sala::sym::test
{

SYMSALA_TEST( external_symbols_have_canonical_identity_input_type_and_effects )
{
    for_subtests( combinations( external_symbol_cases ),
        [ & ]( const ExternalSymbolCase &entry )
    {
        const auto symbol = describe_external( entry.name );
        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.kind,
            .expected = entry.kind
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.input_type,
            .expected = entry.input_type
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.may_observe_memory,
            .expected = entry.may_observe_memory
        } );
    } );
}

SYMSALA_TEST( unknown_external_symbols_remain_conservative )
{
    for_subtests( combinations( unknown_external_symbols ),
        [ & ]( const char *name )
    {
        const auto symbol = describe_external( name );
        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.kind,
            .expected = ExternalSymbol::Kind::Unknown
        } );
        SYMSALA_CHECK( !symbol.input_type );
        SYMSALA_CHECK( symbol.may_observe_memory );
    } );
}

SYMSALA_TEST( external_symbol_lookup_uses_the_entire_bounded_name )
{
    const std::array suffixes = { std::string_view( "_suffix" ),
        std::string_view( "\0suffix", 7 ) };

    for_subtests( combinations( external_symbol_cases, suffixes ),
        [ & ]( const ExternalSymbolCase &entry, const std::string_view suffix )
    {
        std::string name( entry.name );
        const auto length = name.size();
        name.append( suffix );

        const auto known_name = std::string_view( name ).substr( 0, length );
        const auto known = describe_external( known_name );
        const auto unknown = describe_external( name );

        SYMSALA_CHECK_EQUAL( {
            .actual = known.kind,
            .expected = entry.kind
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = known.input_type,
            .expected = entry.input_type
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = known.may_observe_memory,
            .expected = entry.may_observe_memory
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = unknown.kind,
            .expected = ExternalSymbol::Kind::Unknown
        } );
        SYMSALA_CHECK( !unknown.input_type );
        SYMSALA_CHECK( unknown.may_observe_memory );
    } );
}

SYMSALA_TEST( external_symbol_descriptions_do_not_borrow_the_name )
{
    for_subtests( combinations( external_symbol_cases ),
        [ & ]( const ExternalSymbolCase &entry )
    {
        ExternalSymbol symbol;
        {
            std::string name( entry.name );
            symbol = describe_external( name );
            name.assign( "different" );
        }

        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.kind,
            .expected = entry.kind
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.input_type,
            .expected = entry.input_type
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = symbol.may_observe_memory,
            .expected = entry.may_observe_memory
        } );
    } );
}

} // namespace sala::sym::test
