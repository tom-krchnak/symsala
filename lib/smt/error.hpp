#pragma once

#include "core/error.hpp"

#include <string_view>


namespace sala::sym::smt
{

struct BackendFailure : exc::Error
{
    explicit BackendFailure( std::string_view reason, exc::loc loc = exc::loc::current() )
        : Error( loc, "SMT backend failure: ", reason )
    {}
};

struct Unsupported : exc::Error
{
    explicit Unsupported( std::string_view reason, exc::loc loc = exc::loc::current() )
        : Error( loc, "SMT unsupported: ", reason )
    {}
};


} // namespace sala::sym::smt
