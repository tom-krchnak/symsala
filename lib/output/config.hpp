#pragma once

#include <filesystem>
#include <functional>


namespace sala::sym::output
{

struct Config
{
    bool enabled = true;
    bool generate_tests = false;

    std::filesystem::path directory = "symsala-output";
    std::filesystem::path source;

    unsigned data_bits = 0;

    std::function< void( const std::filesystem::path & ) > on_create;
};

} // namespace sala::sym::output
