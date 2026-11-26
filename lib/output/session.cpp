#include "output/session.hpp"

#include <boost/uuid/detail/sha1.hpp>

#include <array>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>


namespace sala::sym::output
{

namespace fs = std::filesystem;

#define FAILURE( ... ) Failure( exc::loc::current(), __VA_ARGS__ )

namespace
{

std::string xml( const std::string &value )
{
    std::string result;

    for ( const unsigned char c : value )
    {
        switch ( c )
        {
            case '&':  result += "&amp;"; break;
            case '<':  result += "&lt;";  break;
            case '>':  result += "&gt;";  break;
            case '"':  result += "&quot;"; break;
            case '\'': result += "&apos;"; break;
            default:
            {
                if ( c >= 32 || c == '\n' || c == '\r' || c == '\t' )
                    result += static_cast< char >( c );

                else
                    throw FAILURE( "invalid control character in XML metadata" );
            }
        }
    }

    return result;
}

std::string timestamp()
{
    using clock = std::chrono::system_clock;
    const auto now = clock::to_time_t( clock::now() );

    std::tm tm{};

#ifndef _WIN32
    if ( !gmtime_r( &now, &tm ) )
#else
    if ( gmtime_s( &tm, &now ) )
#endif
    {
        // TODO: warning( "cannot obtain output creation time" );
        return "1970-01-01T00:00:00";
    }

    std::ostringstream out;
    out << std::put_time( &tm, "%Y-%m-%dT%H:%M:%SZ" );

    return out.str();
}

std::string document( const std::string &root, const std::string &body )
{
    return std::string( "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n" )
        + "<!DOCTYPE " + root + " PUBLIC\n"
        + "  \"//IDN sosy-lab.org//DTD test-format " + root + " 1.1//EN\""
        + "  \"https://sosy-lab.org/test-format/" + root + "-1.1.dtd\""
        + ">\n"
        + "<" + root + ">\n"
        + body + "\n"
        + "</" + root + ">\n";
}

std::string source_hash( const fs::path &path )
{
    std::ifstream in( path, std::ios::binary );
    if ( !in )
        throw FAILURE( "cannot read source copy for hashing: ", path );

    boost::uuids::detail::sha1 sha;
    std::array< char, 8192 > buffer;

    while ( in.read( buffer.data(), buffer.size() ) || in.gcount() )
        sha.process_bytes( buffer.data(), in.gcount() );

    if ( in.bad() )
        throw FAILURE( "cannot hash source copy: ", path );

    unsigned digest[ 5 ];
    sha.get_digest( digest );

    std::ostringstream out;
    out << std::hex << std::setfill( '0' );

    for ( const auto word : digest )
        out << std::setw( 8 ) << word;

    return out.str();
}

void warning( const fs::path &directory, std::string_view message ) noexcept
{
    try
    {
        std::error_code error;
        const auto logs = directory / "logs";
        fs::create_directory( logs, error );

        if ( !error )
        {
            std::ofstream out( logs / "warnings.log", std::ios::app );
            out << "Warning: " << message << '\n';
            out.close();

            if ( out )
                return;
        }
    }
    catch ( ... )
    {}
}

} // namespace

Session::Session( const Config &config, unsigned program_bits,
        const std::string &target )
    : _config( config )
{
    try
    {
        init( program_bits, target );
    }
    catch ( fs::filesystem_error &error )
    {
        throw FAILURE( error.what() );
    }
}

void Session::init( unsigned program_bits, const std::string &target)
{
    std::string program_file;

    if ( _config.generate_tests )
    {
        _config.source = fs::absolute(_config.source );
        if ( !fs::is_regular_file( _config.source ) )
            throw FAILURE( "source is not a regular file: ", _config.source );

        auto path = fs::path( ".." ) / "source" / _config.source.filename();
        program_file = xml( path.generic_string() );
    }

    const auto base = fs::absolute(_config.directory );
    for ( u64 suffix = 0; ; ++suffix )
    {
        const fs::path candidate = suffix
            ? fs::path( base.string() + '-' + std::to_string( suffix ) )
            : base;

        std::error_code error;
        if ( fs::create_directory( candidate, error ) )
        {
            _directory = candidate;
            break;
        }

        if ( error && error != std::errc::file_exists )
        {
            throw FAILURE( "cannot reserve output directory ",
                candidate, ": ", error.message() );
        }
        if ( suffix == std::numeric_limits< u64 >::max() )
            throw FAILURE( "output directory suffixes exhausted" );
    }

    if (_config.generate_tests )
    {
        fs::create_directory( _directory / "tests" );
        fs::create_directory( _directory / ".pending" );
        fs::create_directory( _directory / "source" );

        const auto &source_name = _config.source.filename();

        const auto pending_source = _directory / ".pending" / source_name;
        fs::copy_file( _config.source, pending_source );
        const auto copied_source = _directory / "source" / source_name;
        fs::rename( pending_source, copied_source );

        std::string hash;
        try
        {
            hash = source_hash( copied_source );
        }
        catch ( const std::exception &error )
        {
            warning( _directory, error.what() );
        }

        const auto spec = "COVER( init(main()), FQL(COVER EDGES(@CALL("
            + target + "))) )";

        const auto metadata = document( "test-metadata",
            "  <sourcecodelang>C</sourcecodelang>\n"
            "  <producer>symsala</producer>\n"
            "  <specification>" + xml( spec ) + "</specification>\n"
            "  <programfile>" + program_file + "</programfile>\n"
            "  <programhash>" + hash + "</programhash>\n"
            "  <entryfunction>main</entryfunction>\n"
            "  <architecture>" + std::to_string( program_bits )
                + "bit</architecture>\n"
            "  <creationtime>" + timestamp() + "</creationtime>\n" );

        publish_file( "metadata.xml", metadata );
    }

    if (_config.on_create )
       _config.on_create( _directory );
}

void Session::publish_file( const fs::path &name, const std::string &data )
{
    const auto temporary = _directory / ".pending" / ( name.string() + ".tmp" );
    const auto final = _directory / "tests" / name;

    std::error_code error;
    const auto status = fs::symlink_status( final, error );

    if ( error && error != std::errc::no_such_file_or_directory )
        throw FAILURE( "cannot inspect output ", final, ": ", error.message() );

    if ( fs::exists( status ) )
        throw FAILURE( "output already exists: ", final );

    std::ofstream out( temporary, std::ios::binary | std::ios::trunc );
    if ( !out )
        throw FAILURE( "cannot create pending output: ", temporary );

    out << data;
    out.close();

    if ( !out )
        throw FAILURE( "cannot write or close output: ", temporary );

    fs::rename( temporary, final, error );
    if ( error )
        throw FAILURE( "cannot publish output ", final, ": ", error.message() );
}

std::string Session::publish( const ConcreteTestCase &test )
{
    ASSERT( _config.generate_tests,
        "test generation was not enabled for this output session" );

    if ( _next_test == std::numeric_limits< u64 >::max() )
        throw FAILURE( "testcase numbering exhausted" );

    std::string body;
    for ( const auto &input : test.inputs )
    {
        std::string value;
        const char *type;

        switch ( input.type )
        {
            case InputType::Int:
            {
                const auto input_value = input.bits < 0x80000000u
                    ? std::int64_t( input.bits )
                    : std::int64_t( input.bits ) - ( std::int64_t( 1 ) << 32 );

                type = "int";
                value = std::to_string( input_value );
                break;
            }
            case InputType::UInt:
            {
                type = "unsigned int";
                value = std::to_string( input.bits );
                break;
            }
            default:
                UNREACHABLE( "invalid testcase input type" );
        }

        body += "  <input type=\"" + std::string( type )
            + "\">" + value + "</input>\n";
    }

    std::ostringstream name;
    name << "test" << std::setfill( '0' ) << std::setw( 4 )
        << _next_test << ".xml";

    publish_file( name.str(), document( "testcase", body ) );
    ++_next_test;

    return ( fs::path( "tests" ) / name.str() ).generic_string();
}

} // namespace sala::sym::output
