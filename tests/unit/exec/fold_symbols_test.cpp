#include "exec/fixture/fold_symbols.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( fold_observers_use_known_symbols_not_a_nondeterministic_prefix )
{
    using Symbol = FoldSymbolFixture::Symbol;
    const std::array symbols =
    {
        Symbol{ "__VERIFIER_nondet_uint", true },
        Symbol{ "__VERIFIER_nondet_u32", true },
        Symbol{ "__VERIFIER_nondet_bool", true },
        Symbol{ "abort", true },
        Symbol{ "__assert_fail", true },
        Symbol{ "exit", true },
        Symbol{ "__VERIFIER_nondet_memory", false },
        Symbol{ "__VERIFIER_nondet_uint_extra", false },
        Symbol{ "__VERIFIER_nondet_memory_extra", false },
        Symbol{ "strlen", false },
        Symbol{ "calloc", false },
        Symbol{ "opaque_reader", false }
    };

    for_subtests( combinations( pointer_widths, symbols ),
        [ & ]( const u32 bits, const Symbol &symbol )
    {
        FoldSymbolFixture f( bits );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.recognized( symbol.name ),
            .expected = symbol.foldable
        } );
    } );
}

SYMSALA_TEST( internal_functions_keep_body_based_observer_analysis )
{
    const std::array names = { "__VERIFIER_nondet_uint",
        "__VERIFIER_nondet_u32", "exit" };

    for_subtests( combinations( pointer_widths, names ),
        [ & ]( const u32 bits, const char *name )
    {
        FoldSymbolFixture f( bits );
        SYMSALA_CHECK( !f.recognized( name, true ) );
    } );
}

} // namespace sala::sym::test
