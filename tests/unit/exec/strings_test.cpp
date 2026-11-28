#include "fixture/strings.hpp"


namespace sala::sym::test
{

SYMSALA_TEST( lengths )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        constexpr std::array< std::string, 3 > cases =
            { "", "abc", std::string( 257, 'x' ) };

        for ( const auto &text : cases )
        {
            subtest( std::to_string( text.size() ), [ & ]
            {
                StringsFixture f( bits );

                const auto ptr = f.pointer_bytes();
                const auto main = f.function( "main", { ptr, ptr } );
                const auto strlen = f.string_function( "strlen" );
                const auto source = f.text( text );
                const auto result_slot = f.global( ptr );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, source } );
                f.emit( main, 0, Opcode::CALL, "fll", { strlen, 0, 1 } );
                f.emit( main, 0, Opcode::RET );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_completed();
                SYMSALA_CHECK( !f.state().comparison );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.static_pointer( f.state(), result_slot ),
                    .expected = text.size(),
                } );
            } );
        }
    } );
}

SYMSALA_TEST( character_search )
{
    struct Case
    {
        std::string text;
        u32 character;
        opt< u64 > first;
        opt< u64 > last;
    };

    const Case cases[] =
    {
        { "ababa", 'a', 0, 4 },
        { "ababa", 'b', 1, 3 },
        { "ababa", 'x', {}, {} },
        { "ababa", 0, 5, 5 },
        { "ababa", 0x100, 5, 5 },
        { "ababa", 0x161, 0, 4 },
        { std::string( "a\xff" ), 0xffffffffu, 1, 1 },
        { "", 0, 0, 0 },
    };

    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto &entry : cases )
        {
            for ( const bool last : { false, true } )
            {
                subtest( std::to_string( entry.character )
                    + ( last ? "/last" : "/first" ), [ & ]
                {
                    StringsFixture f( bits );

                    const auto ptr = f.pointer_bytes();
                    const auto main = f.function( "main", { ptr, ptr } );
                    const auto search = f.string_function( last ? "strrchr" : "strchr" );
                    const auto source = f.text( entry.text );
                    const auto result_slot = f.global( ptr );
                    const auto character = f.constant( entry.character, 4 );
                    f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                    f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, source } );
                    f.emit( main, 0, Opcode::CALL, "fllc", { search, 0, 1, character } );
                    f.emit( main, 0, Opcode::RET );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Exhausted,
                    } );
                    f.check_completed();
                    const auto offset = last ? entry.last : entry.first;
                    const auto base = *f.state().constants[ source ].numeral_u64();
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.static_pointer( f.state(), result_slot ),
                        .expected = offset ? base + *offset : 0,
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( string_comparisons )
{
    struct Case
    {
        std::string left;
        std::string right;
        u64 bound;
        u32 complete;
        u32 bounded;
    };
    const Case cases[] = {
        { "abc", "abc", 9, 0, 0 },
        { "ab", "ac", 1, 0xffffffffu, 0 },
        { "ab", "ac", 2, 0xffffffffu, 0xffffffffu },
        { "", "a", 1, 0xffffff9fu, 0xffffff9fu },
        { "a", "", 1, 97, 97 },
        { "a", "aB", 7, 0xffffffbeu, 0xffffffbeu },
        { std::string( "\x80z" ), std::string( "\x7fy" ), 2, 1, 1 },
        { "a", "b", 0, 0xffffffffu, 0 },
    };
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto &entry : cases )
        {
            for ( const bool bounded : { false, true } )
            {
                subtest( bounded ? "strncmp" : "strcmp", [ & ]
                {
                    StringsFixture f( bits );

                    const auto ptr = f.pointer_bytes();
                    const auto main = f.function( "main", { ptr, ptr, ptr } );
                    const auto compare = f.string_function( bounded ? "strncmp" : "strcmp" );
                    const auto left = f.text( entry.left );
                    const auto right = f.text( entry.right );
                    const auto result_slot = f.global( 4 );
                    const auto bound = f.constant( entry.bound, ptr );
                    f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                    f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, left } );
                    f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, right } );
                    if ( bounded )
                        f.emit( main, 0, Opcode::CALL, "flllc", { compare, 0, 1, 2, bound } );
                    else
                        f.emit( main, 0, Opcode::CALL, "flll", { compare, 0, 1, 2 } );
                    f.emit( main, 0, Opcode::RET );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Exhausted,
                    } );
                    f.check_completed();
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.result_bits( f.state(), result_slot ),
                        .expected = bounded ? entry.bounded : entry.complete,
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( substring_candidates )
{
    struct Case
    {
        const char *haystack;
        const char *needle;
        opt< u64 > offset;
    };
    const Case cases[] = {
        { "ababa", "aba", 0 },
        { "aaaab", "aab", 2 },
        { "abc", "", 0 },
        { "abc", "bc", 1 },
        { "abc", "cd", {} },
        { "", "a", {} },
        { "", "", 0 },
    };
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const auto &entry : cases )
        {
            subtest( std::string( entry.haystack ) + ":" + entry.needle, [ & ]
            {
                StringsFixture f( bits );

                const auto ptr = f.pointer_bytes();
                const auto main = f.function( "main", { ptr, ptr, ptr } );
                const auto strstr = f.string_function( "strstr" );
                const auto haystack = f.text( entry.haystack );
                const auto needle = f.text( entry.needle );
                const auto result_slot = f.global( ptr );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, haystack } );
                f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, needle } );
                f.emit( main, 0, Opcode::CALL, "flll", { strstr, 0, 1, 2 } );
                f.emit( main, 0, Opcode::RET );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_completed();
                const auto base = *f.state().constants[ haystack ].numeral_u64();
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.static_pointer( f.state(), result_slot ),
                    .expected = entry.offset ? base + *entry.offset : 0,
                } );
            } );
        }
    } );
}

SYMSALA_TEST( stop_at_terminator )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "strlen", "strchr", "strrchr", "strcmp", "strncmp" } )
        {
            subtest( name, [ & ]
            {
                StringsFixture f( bits );

                const auto ptr = f.pointer_bytes();
                const bool compared = name == "strcmp" || name == "strncmp";
                const auto main = f.function( "main", { ptr, ptr } );
                const auto function = f.string_function( name );
                const auto result_slot = f.global( compared ? 4 : ptr );
                const auto two = f.constant( 2, ptr );
                const auto zero = f.constant( 0, 1 );
                const auto character = f.constant( 0, 4 );
                f.emit( main, 0, Opcode::MALLOC, "lc", { 1, two } );
                f.emit( main, 0, Opcode::STORE, "lc", { 1, zero } );
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                if ( name == "strlen" )
                    f.emit( main, 0, Opcode::CALL, "fll", { function, 0, 1 } );
                else if ( name == "strcmp" )
                    f.emit( main, 0, Opcode::CALL, "flll", { function, 0, 1, 1 } );
                else if ( name == "strncmp" )
                    f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 1, two } );
                else
                    f.emit( main, 0, Opcode::CALL, "fllc", { function, 0, 1, character } );
                f.emit( main, 0, Opcode::RET );

                const auto result = f.run();

                SYMSALA_CHECK_EQUAL( {
                    .actual = result,
                    .expected = exec::RunResult::Exhausted,
                } );
                f.check_completed();
                if ( compared )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.result_bits( f.state(), result_slot ),
                        .expected = 0u,
                    } );
                }
                else if ( name == "strlen" )
                {
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.static_pointer( f.state(), result_slot ),
                        .expected = 0u,
                    } );
                }
                else
                    SYMSALA_CHECK( f.static_pointer( f.state(), result_slot ) != 0 );
            } );
        }
    } );
}

SYMSALA_TEST( zero_bound_and_empty_needle )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool bounded : { false, true } )
        {
            StringsFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr, ptr } );
            const auto function = f.string_function( bounded ? "strncmp" : "strstr" );
            const auto empty = f.text( "" );
            const auto result_slot = f.global( bounded ? 4 : ptr );
            const auto zero = f.constant( 0, ptr );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            if ( bounded )
                f.emit( main, 0, Opcode::CALL, "flccc", { function, 0, zero, zero, zero } );
            else
            {
                f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, empty } );
                f.emit( main, 0, Opcode::CALL, "flcl", { function, 0, zero, 1 } );
            }
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_completed();
            SYMSALA_CHECK_EQUAL( {
                .actual = f.result_bits( f.state(), result_slot ),
                .expected = 0u,
            } );
        }
    } );
}

SYMSALA_TEST( symbolic_terminator )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr } );
        const auto strlen = f.string_function( "strlen" );
        const auto input = f.external( "__VERIFIER_nondet_uchar", { ptr } );
        const auto buffer = f.global( 2 );
        const auto result_slot = f.global( ptr );
        const auto zero = f.constant( 0, 2 );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, zero } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, buffer } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::CALL, "fll", { strlen, 0, 1 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        unsigned empty = 0;
        unsigned one = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            empty += f.static_pointer( state, result_slot ) == 0;
            one += f.static_pointer( state, result_slot ) == 1;
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = empty,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = one,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( symbolic_comparison_replay )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        f.generation();
        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, 4 } );
        const auto input = f.external( "__VERIFIER_nondet_uchar", { ptr } );
        const auto strcmp = f.string_function( "strcmp" );
        const auto target = f.external( "reach_error" );
        const auto buffer = f.global( 2 );
        const auto zero = f.constant( 0, 2 );
        const auto right = f.text( "a" );
        const auto expected = f.constant( 0, 4 );
        f.emit( main, 0, Opcode::COPY, "sc", { buffer, zero } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, buffer } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, right } );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 0, 3 } );
        f.emit( main, 0, Opcode::CALL, "flll", { strcmp, 0, 1, 2 } );
        const auto good = f.equal_branch( main, 0, 3, expected );
        f.emit( main, good, Opcode::CALL, "f", { target } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Covered,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = input_decimal( f.check_test().concrete.inputs[ 0 ] ),
            .expected = "97",
        } );
        SYMSALA_CHECK( !f.covered_state().comparison );
    } );
}

SYMSALA_TEST( symbolic_substring_candidates )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr } );
        const auto strstr = f.string_function( "strstr" );
        const auto input = f.external( "__VERIFIER_nondet_uchar", { ptr } );
        const auto haystack = f.global( 3 );
        const auto initial = f.constant( 0x6200, 3 );
        const auto needle = f.text( "b" );
        const auto result_slot = f.global( ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { haystack, initial } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, haystack } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, needle } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
        f.emit( main, 0, Opcode::CALL, "flll", { strstr, 0, 1, 2 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 3u,
        } );
        unsigned absent = 0;
        unsigned first = 0;
        unsigned second = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            SYMSALA_CHECK( !state.comparison );
            const auto base = *state.statics[ haystack ].numeral_u64();
            const auto pointer = f.static_pointer( state, result_slot );
            absent += pointer == 0;
            first += pointer == base;
            second += pointer == base + 1;
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = absent,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = first,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = second,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( symbolic_bound )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr } );
        const auto strncmp = f.string_function( "strncmp" );
        const auto input = f.external( "__VERIFIER_nondet_size_t", { ptr } );
        const auto left = f.text( "a" );
        const auto right = f.text( "b" );
        const auto result_slot = f.global( 4 );
        const auto three = f.constant( 3, ptr );
        f.emit( main, 0, Opcode::ADDRESS, "ll", { 1, 0 } );
        f.emit( main, 0, Opcode::CALL, "fl", { input, 1 } );
        f.emit( main, 0, Opcode::REM, "llc", { 0, 0, three }, "u" );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 1, result_slot } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 2, left } );
        f.emit( main, 0, Opcode::ADDRESS, "lc", { 3, right } );
        f.emit( main, 0, Opcode::CALL, "fllll", { strncmp, 1, 2, 3, 0 } );
        f.emit( main, 0, Opcode::RET );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.executor->num_states(),
            .expected = 2u,
        } );
        unsigned equal = 0;
        unsigned less = 0;
        for ( u64 i = 0; i < f.executor->num_states(); ++i )
        {
            const auto &state = f.state( i );
            SYMSALA_CHECK_EQUAL( {
                .actual = state.status(),
                .expected = exec::State::Status::Completed,
            } );
            equal += f.result_bits( state, result_slot ) == 0;
            less += f.result_bits( state, result_slot ) == 0xffffffffu;
        }
        SYMSALA_CHECK_EQUAL( {
            .actual = equal,
            .expected = 1u,
        } );
        SYMSALA_CHECK_EQUAL( {
            .actual = less,
            .expected = 1u,
        } );
    } );
}

SYMSALA_TEST( unterminated_source )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "strlen", "strchr", "strrchr" } )
        {
            StringsFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr, ptr } );
            const auto function = f.string_function( name );
            const auto result_slot = f.global( ptr );
            const auto one = f.constant( 1, ptr );
            const auto x = f.constant( 'x', 1 );
            const auto character = f.constant( 'x', 4 );
            const auto sentinel = f.constant( 123, ptr );
            f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
            f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
            f.emit( main, 0, Opcode::MALLOC, "lc", { 1, one } );
            f.emit( main, 0, Opcode::STORE, "lc", { 1, x } );
            if ( name == "strlen" )
                f.emit( main, 0, Opcode::CALL, "fll", { function, 0, 1 } );
            else
                f.emit( main, 0, Opcode::CALL, "fllc", { function, 0, 1, character } );
            f.emit( main, 0, Opcode::RET );

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            if ( name == "strchr" )
            {
                f.check_completed();
                SYMSALA_CHECK( f.static_pointer( f.state(), result_slot ) != 123 );
            }
            else
            {
                f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
                SYMSALA_CHECK_EQUAL( {
                    .actual = f.static_pointer( f.state(), result_slot ),
                    .expected = 123u,
                } );
            }
        }
    } );
}

SYMSALA_TEST( invalid_signatures )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "strlen", "strchr", "strrchr", "strcmp",
                "strncmp", "strstr" } )
        {
            for ( unsigned mode = 0; mode < 3; ++mode )
            {
                subtest( name + ":" + std::to_string( mode ), [ & ]
                {
                    StringsFixture f( bits );

                    const auto ptr = f.pointer_bytes();
                    const bool character = name == "strchr" || name == "strrchr";
                    const bool integer = name == "strcmp" || name == "strncmp";
                    const auto result_size = integer ? 4 : ptr;
                    const auto main = f.function( "main", { ptr, ptr } );
                    const auto result_slot = f.global( result_size );
                    const auto ret = mode == 1 ? 1 : ptr;
                    u32 function;
                    if ( name == "strlen" )
                        function = f.external( name, { ret, ptr } );
                    else if ( character )
                        function = f.external( name, { ret, ptr, 4 } );
                    else if ( name == "strncmp" )
                        function = f.external( name, { ret, ptr, ptr, ptr } );
                    else
                        function = f.external( name, { ret, ptr, ptr } );
                    const auto empty = f.text( "" );
                    const auto byte = f.constant( 0, 1 );
                    const auto word = f.constant( 0, character ? 4 : ptr );
                    const auto sentinel = f.constant( 123, result_size );
                    f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
                    f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                    f.emit( main, 0, Opcode::ADDRESS, "lc", { 1, empty } );
                    const auto argument = mode == 2 ? byte : word;
                    if ( mode == 0 )
                        f.emit( main, 0, Opcode::CALL, "fl", { function, 0 } );
                    else if ( name == "strlen" )
                        f.emit( main, 0, Opcode::CALL, "flc", { function, 0, argument } );
                    else if ( name == "strncmp" )
                        f.emit( main, 0, Opcode::CALL, "flllc", { function, 0, 1, 1, argument } );
                    else
                        f.emit( main, 0, Opcode::CALL, "fllc", { function, 0, 1, argument } );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Incomplete,
                    } );
                    f.check_incomplete();
                    SYMSALA_CHECK( !f.state().comparison );
                    SYMSALA_CHECK_EQUAL( {
                        .actual = f.result_bits( f.state(), result_slot ),
                        .expected = 123u,
                    } );
                } );
            }
        }
    } );
}

SYMSALA_TEST( address_wraparound )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        StringsFixture f( bits );

        const auto ptr = f.pointer_bytes();
        const auto main = f.function( "main", { ptr, ptr, ptr, ptr } );
        const auto strlen = f.string_function( "strlen" );
        const auto result_slot = f.global( ptr );
        const auto zero = f.constant( 0, ptr );
        const auto max = f.constant( f.config.layout.max(), ptr );
        const auto x = f.constant( 'x', 1 );
        const auto sentinel = f.constant( 123, ptr );
        f.emit( main, 0, Opcode::COPY, "sc", { result_slot, sentinel } );
        f.emit( main, 0, Opcode::ADDRESS, "ls", { 3, result_slot } );
        f.emit( main, 0, Opcode::MALLOC, "lc", { 0, zero } );
        f.emit( main, 0, Opcode::SUB, "lcl", { 1, max, 0 }, "u" );
        f.emit( main, 0, Opcode::MALLOC, "ll", { 2, 1 } );
        f.emit( main, 0, Opcode::COPY, "lc", { 0, max } );
        f.emit( main, 0, Opcode::STORE, "lc", { 0, x } );
        f.emit( main, 0, Opcode::CALL, "fll", { strlen, 3, 0 } );

        const auto result = f.run();

        SYMSALA_CHECK_EQUAL( {
            .actual = result,
            .expected = exec::RunResult::Exhausted,
        } );
        f.check_fault( { .expected = mem::FaultKind::OutOfBounds } );
        SYMSALA_CHECK_EQUAL( {
            .actual = f.static_pointer( f.state(), result_slot ),
            .expected = 123u,
        } );
    } );
}

SYMSALA_TEST( dispatch_priority )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const std::string name : { "strlen", "strchr", "strrchr", "strcmp",
                "strncmp", "strstr" } )
        {
            for ( const bool intercepted : { false, true } )
            {
                subtest( name + ( intercepted ? "/target" : "/defined" ), [ & ]
                {
                    StringsFixture f( bits );

                    f.generation( intercepted ? name : "reach_error" );
                    const auto main = f.function( "main" );
                    const auto function = f.function( name );
                    f.program.function_ref( function ).set_external( intercepted );
                    const auto target = f.external( "reach_error" );
                    f.emit( main, 0, Opcode::CALL, "f", { function } );
                    f.emit( main, 0, Opcode::CALL, "f", { target } );
                    f.emit( function, 0, Opcode::RET );

                    const auto result = f.run();

                    SYMSALA_CHECK_EQUAL( {
                        .actual = result,
                        .expected = exec::RunResult::Covered,
                    } );
                    SYMSALA_CHECK( !f.covered_state().comparison );
                    SYMSALA_CHECK( f.check_test().concrete.inputs.empty() );
                } );
            }
        }
    } );
}

SYMSALA_TEST( invalid_sources_and_buffers )
{
    for_pointer_widths( [ & ]( u32 bits )
    {
        for ( const bool result_bad : { false, true } )
        {
            StringsFixture f( bits );

            const auto ptr = f.pointer_bytes();
            const auto main = f.function( "main", { ptr } );
            const auto strlen = f.string_function( "strlen" );
            const auto result_slot = f.global( ptr );
            const auto empty = f.text( "" );
            const auto zero = f.constant( 0, ptr );
            if ( result_bad )
            {
                f.emit( main, 0, Opcode::ADDRESS, "lc", { 0, empty } );
                f.emit( main, 0, Opcode::CALL, "fcl", { strlen, zero, 0 } );
            }
            else
            {
                f.emit( main, 0, Opcode::ADDRESS, "ls", { 0, result_slot } );
                f.emit( main, 0, Opcode::CALL, "flc", { strlen, 0, zero } );
            }

            const auto result = f.run();

            SYMSALA_CHECK_EQUAL( {
                .actual = result,
                .expected = exec::RunResult::Exhausted,
            } );
            f.check_fault( { .expected = mem::FaultKind::InvalidAccess } );
            SYMSALA_CHECK( f.state().comparison );
        }
    } );
}

} // namespace sala::sym::test
