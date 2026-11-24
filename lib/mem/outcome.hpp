#pragma once

#include "expr/expr.hpp"
#include "mem/error.hpp"
#include "utils/expected.hpp"

#include <utility>


namespace sala::sym::mem
{

template< typename State, typename T >
struct Success
{
    State state;
    T value;
};

template< typename State, typename T >
struct Outcome
{
    Outcome( Expr guard, Success< State, T > success )
        : guard( std::move( guard ) )
        , _result( std::move( success ) )
    {}

    Outcome( Expr guard, Error error )
        : guard( std::move( guard ) )
        , _result( util::unexpected{ std::move( error ) } )
    {}

    [[nodiscard]] bool is_success() const
    {
        return _result.has_value();
    }

    [[nodiscard]] bool is_error() const
    {
        return !is_success();
    }

    [[nodiscard]] bool is_fault() const
    {
        return is_error() && error().is_fault();
    }

    [[nodiscard]] bool is_incomplete() const
    {
        return is_error() && error().is_incomplete();
    }

    T &value()
    {
        return _result.value().value;
    }

    const T &value() const
    {
        return _result.value().value;
    }

    State &state()
    {
        return _result.value().state;
    }

    const State &state() const
    {
        return _result.value().state;
    }

    const Error &error() const
    {
        return _result.error();
    }

    const Fault &fault() const
    {
        return error().fault();
    }

    const Incomplete &incomplete() const
    {
        return error().incomplete();
    }

    Expr guard;

private:

    util::expected< Success< State, T >, Error > _result;
};

} // namespace sala::sym::mem
