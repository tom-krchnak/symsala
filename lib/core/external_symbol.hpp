#pragma once

#include "core/input.hpp"
#include "core/types.hpp"

#include <string_view>


namespace sala::sym
{

struct ExternalSymbol
{
    enum class Kind
    {
        Unknown,
        ScalarInput,
        MemoryInput,
        Abort,
        AssertFail,
        Exit,
        FpClass32,
        FpClass64,
        Calloc,
        Realloc,
        Puts,
        Printf,
        Strcpy,
        Strncpy,
        Memcmp,
        Strlen,
        Strchr,
        Strrchr,
        Strcmp,
        Strncmp,
        Strstr,
    };

    Kind kind = Kind::Unknown;
    opt< InputType > input_type;
    bool may_observe_memory = true;
};

ExternalSymbol describe_external( std::string_view name );

} // namespace sala::sym
