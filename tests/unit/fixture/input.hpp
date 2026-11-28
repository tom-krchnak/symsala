#pragma once

#include "analysis/test_case.hpp"


namespace sala::sym::test
{

struct InputCase
{
    const char *suffix;
    InputType type;
    u32 fixed_width;
    const char *c_type;
    bool is_signed;

    u32 width( u32 pointer_bits ) const
    {
        return fixed_width ? fixed_width : pointer_bits;
    }
};

inline constexpr InputCase input_cases[] = {
    { "int", InputType::Int, 32, "int", true },
    { "uint", InputType::UInt, 32, "unsigned int", false },
    { "u32", InputType::UInt, 32, "unsigned int", false },
    { "char", InputType::Char, 8, "char", true },
    { "uchar", InputType::UChar, 8, "unsigned char", false },
    { "bool", InputType::Bool, 8, "bool", false },
    { "short", InputType::Short, 16, "short", true },
    { "ushort", InputType::UShort, 16, "unsigned short", false },
    { "long", InputType::Long, 0, "long", true },
    { "ulong", InputType::ULong, 0, "unsigned long", false },
    { "size_t", InputType::SizeT, 0, "size_t", false },
    { "ulonglong", InputType::ULongLong, 64, "unsigned long long", false },
    { "uint128", InputType::UInt128, 128, "unsigned __int128", false },
};

} // namespace sala::sym::test
