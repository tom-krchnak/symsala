#pragma once

#include "analysis/test_case.hpp"
#include "core/error.hpp"
#include "output/config.hpp"

#include <string>
#include <string_view>


namespace sala::sym::output
{

struct Failure : exc::Error
{
    template< typename... Args>
    explicit Failure( exc::loc loc, Args &&... args )
        : Error( loc, "output failure: ", std::forward< Args >( args )... )
    {}
};

struct Session
{
    Session( const Config &, u32 program_bits, const std::string &target );

    const std::filesystem::path &directory() const
    {
        return _directory;
    }

    std::string publish( const ConcreteTestCase & );

private:

    Config _config;
    u32 _program_bits;

    std::filesystem::path _directory;

    u64 _next_test = 1;

    void init( unsigned program_bits, const std::string &target);
    void publish_file( const std::filesystem::path &, const std::string & );
};

} // namespace sala::sym::output
