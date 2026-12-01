#include "analysis/test_case.hpp"
#include "core/error.hpp"

#include <boost/lexical_cast.hpp>
#include <boost/multiprecision/cpp_int.hpp>

#include <bit>
#include <limits>


namespace sala::sym
{

InputInfo input_info( InputType type, u32 pointer_bits )
{
    switch ( type )
    {
        case InputType::Int:       return { "int", 32, true };
        case InputType::UInt:      return { "unsigned int", 32, false };
        case InputType::Char:      return { "char", 8, true };
        case InputType::UChar:     return { "unsigned char", 8, false };
        case InputType::Bool:      return { "bool", 8, false };
        case InputType::Short:     return { "short", 16, true };
        case InputType::UShort:    return { "unsigned short", 16, false };
        case InputType::ULongLong: return { "unsigned long long", 64, false };
        case InputType::UInt128:   return { "unsigned __int128", 128, false };
        case InputType::Float:     return { "float", 32, false };
        case InputType::Double:    return { "double", 64, false };
        case InputType::Long:
        case InputType::ULong:
        case InputType::SizeT:
            ASSERT( pointer_bits == 32 || pointer_bits == 64,
                "unsupported input data model" );
            if ( type == InputType::Long )
                return { "long", pointer_bits, true };
            if ( type == InputType::ULong )
                return { "unsigned long", pointer_bits, false };
            return { "size_t", pointer_bits, false };
    }

    UNREACHABLE( "invalid testcase input type" );
}

opt< u64 > replay_nan_bits( InputType type )
{
    if ( type == InputType::Float )
        return 0x7fc00000;
    if ( type == InputType::Double )
        return 0x7ff8000000000000;
    return {};
}

namespace
{

template< typename Float, typename Bits >
std::string floating_decimal( Bits bits )
{
    static_assert( std::numeric_limits< Float >::is_iec559 );

    Float num = std::bit_cast< Float >( bits );
    const auto text = boost::lexical_cast< std::string >( num );

    Float parsed;
    const bool invalid = !boost::conversion::try_lexical_convert( text, parsed )
        || std::bit_cast< Bits >( parsed ) != bits;

    if ( invalid )
    {
        throw EXEC_ERROR( "testcase floating-point input"
            " cannot round-trip through TestCoCa" );
    }

    return text;
}

} // namespace

std::string input_decimal( const ConcreteInput &input )
{
    using boost::multiprecision::int256_t;

    const auto info = input_info( input.type, input.width );
    ASSERT( input.width == info.width,
        "testcase input width does not match its type" );
    ASSERT( input.width > 0 && input.width <= 128,
        "unsupported testcase input width" );

    int256_t value = input.high;
    value <<= 64;
    value += input.low;
    const int256_t limit = int256_t( 1 ) << input.width;

    ASSERT( value < limit, "testcase input exceeds its bit width" );
    ASSERT( input.type != InputType::Bool || value <= 1,
        "testcase boolean must be zero or one" );

    if ( input.type == InputType::Float )
        return floating_decimal< float >( static_cast< u32 >( input.low ) );
    if ( input.type == InputType::Double )
        return floating_decimal< double >( input.low );

    if ( info.is_signed && ( value & ( limit >> 1 ) ) != 0 )
        value -= limit;

    return value.convert_to< std::string >();
}

} // namespace sala::sym
