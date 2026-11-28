#pragma once

#include "framework.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>


namespace sala::sym::test
{

struct TemporaryDirectory
{
    TemporaryDirectory()
    {
        const auto pattern = ( std::filesystem::temp_directory_path()
            / "symsala-unit-XXXXXX" ).string();
        std::vector< char > buffer( pattern.begin(), pattern.end() );
        buffer.push_back( '\0' );
        const auto directory = ::mkdtemp( buffer.data() );
        SYMSALA_CHECK( directory != nullptr );
        path = directory;
    }

    TemporaryDirectory( const TemporaryDirectory & ) = delete;
    TemporaryDirectory &operator=( const TemporaryDirectory & ) = delete;

    ~TemporaryDirectory()
    {
        std::error_code error;
        std::filesystem::remove_all( path, error );
    }

    std::filesystem::path path;
};

inline std::string read_text( const std::filesystem::path &path )
{
    std::ifstream stream( path );
    SYMSALA_CHECK( stream.good() );
    return { std::istreambuf_iterator< char >( stream ), {} };
}

} // namespace sala::sym::test
