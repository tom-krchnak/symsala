#include "framework.hpp"
#include "utils/string.hpp"

#include <string_view>

namespace sala::sym::test
{

SYMSALA_TEST( strings_and_views )
{
    const std::string message = "prefix: details: suffix";
    const std::string needle = "details";
    SYMSALA_CHECK( util::contains( message, needle ) );
    SYMSALA_CHECK( util::contains( message, "prefix" ) );
    SYMSALA_CHECK( util::contains( message, "suffix" ) );
    SYMSALA_CHECK( util::contains( message, message ) );
    SYMSALA_CHECK( !util::contains( message, "missing" ) );
    SYMSALA_CHECK( !util::contains( message, "DETAILS" ) );

    const std::string_view view = message;
    SYMSALA_CHECK( util::contains( view, std::string_view( needle ) ) );
    SYMSALA_CHECK( util::contains( std::string( "temporary" ), "temp" ) );
}

SYMSALA_TEST( empty_and_null_substrings )
{
    using namespace std::string_view_literals;
    SYMSALA_CHECK( util::contains( "", "" ) );
    SYMSALA_CHECK( util::contains( "text", "" ) );
    SYMSALA_CHECK( !util::contains( "", "text" ) );
    SYMSALA_CHECK( !util::contains( "text", "longer text" ) );
    SYMSALA_CHECK( util::contains( "a\0bc"sv, "\0b"sv ) );
    SYMSALA_CHECK( !util::contains( "a\0bc"sv, "ac"sv ) );
}

SYMSALA_TEST( character_overload )
{
    using namespace std::string_view_literals;
    SYMSALA_CHECK( util::contains( "abc", 'b' ) );
    SYMSALA_CHECK( !util::contains( "abc", 'z' ) );
    SYMSALA_CHECK( !util::contains( "", 'a' ) );
    SYMSALA_CHECK( util::contains( "a\0b"sv, '\0' ) );
}

} // namespace sala::sym::test
