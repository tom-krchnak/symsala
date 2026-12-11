#include "search/fixture/scouted.hpp"
#include "fixture/combinations.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( scouting_requires_a_known_external_scalar_input )
{
    using Symbol = ScoutedFixture::Symbol;
    const std::array symbols =
    {
        Symbol{ "__VERIFIER_nondet_uint", true },
        Symbol{ "__VERIFIER_nondet_u32", true },
        Symbol{ "__VERIFIER_nondet_bool", true },
        Symbol{ "__VERIFIER_nondet_float", true },
        Symbol{ "__VERIFIER_nondet_uint_extra", false },
        Symbol{ "__VERIFIER_nondet_memory_extra", false },
        Symbol{ "__VERIFIER_nondet_memory", false },
        Symbol{ "strlen", false },
        Symbol{ "opaque_input", false }
    };

    for_subtests( combinations( symbols ), [ & ]( const Symbol &symbol )
    {
        ScoutedFixture f( ScoutedFixture::Entry::Clock, symbol.name );
        auto search = f.astar();
        auto &first = f.at_goal( 0, 10 );
        auto &second = f.at_goal( 1, 0 );
        search->start( first );
        f.check_next( *search, first );
        exec::State *split[] = { &first, &second };

        search->update( first, split );

        f.check_next( *search, symbol.scouted ? first : second );
    } );
}

} // namespace sala::sym::test
