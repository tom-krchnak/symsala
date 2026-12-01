#pragma once

#include "core/types.hpp"

#include <string>
#include <vector>


namespace sala::sym
{

enum class InputType
{
    Int,
    UInt,
    Char,
    UChar,
    Bool,
    Short,
    UShort,
    Long,
    ULong,
    SizeT,
    ULongLong,
    UInt128,
    Float,
    Double,
};

struct InputInfo
{
    const char *c_type;
    u32 width;
    bool is_signed;
    bool replayable = true;
};

InputInfo input_info( InputType, u32 pointer_bits );

struct ConcreteInput
{
    InputType type;
    u32 width;

    u64 low = 0;
    u64 high = 0;
};

// Positive quiet NaN encoding accepted by the native replay format.
opt< u64 > replay_nan_bits( InputType );
std::string input_decimal( const ConcreteInput & );

struct ConcreteTestCase
{
    std::vector< ConcreteInput > inputs;
};

struct GeneratedTest
{
    ConcreteTestCase concrete;
    std::string filename;
};

struct GenerationResult
{
    bool requested = false;

    std::vector< GeneratedTest > tests;
    opt< std::string > failure;
};

} // namespace sala::sym
