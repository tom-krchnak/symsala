#pragma once

#include <stdexcept>


namespace sala::sym::smt
{

struct BackendFailure : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

struct Unsupported : std::runtime_error
{
    using std::runtime_error::runtime_error;
};


} // namespace sala::sym::smt
