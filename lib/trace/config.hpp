#pragma once

#include "core/types.hpp"
#include "core/error.hpp"

#include <filesystem>


namespace sala::sym::trace
{

struct Config
{
    std::filesystem::path file;

    u64 max_events = 10000;
    u32 memory_bytes = 0;
    u64 skip_events = 0;

    bool enabled() const
    {
        return !file.empty();
    }

    void validate() const
    {
        if ( file.empty() || file.string().find( '\0' ) != std::string::npos )
            throw ERROR( "trace requires a valid filename" );
        if ( max_events == 0 || max_events > 1000000 )
            throw ERROR( "trace event limit must be between 1 and 1000000" );
        if ( skip_events > 1000000000 )
            throw ERROR( "trace skip count must be between 0 and 1000000000" );
        if ( memory_bytes > 256 )
            throw ERROR( "trace memory capture is limited to 256 bytes per snapshot" );
    }
};

} // namespace sala::sym::trace
