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
};

struct ConcreteInput
{
    InputType type;
    u64 bits;
};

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
