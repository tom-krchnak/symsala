#pragma once

#include "core/error.hpp"
#include "mem/error.hpp"

#include <string>
#include <utility>
#include <variant>


namespace sala::sym::exec
{

struct QueryUnsatisfiable {};

enum class QueryFailureKind
{
    Unknown,
    Timeout,
    Unsupported,
    Failure,
};

struct QueryFailure
{
    QueryFailureKind kind;
    std::string reason;
};

mem::Incomplete to_incomplete( const QueryFailure & );

template< typename T >
struct QueryResult
{
    QueryResult( T value )
        : _data( std::move( value ) )
    {}

    QueryResult( QueryUnsatisfiable unsat )
        : _data( unsat )
    {}

    QueryResult( QueryFailure failure )
        : _data( std::move( failure ) )
    {}

    [[nodiscard]] bool has_value() const
    {
        return std::holds_alternative< T >( _data );
    }

    [[nodiscard]] bool is_unsat() const
    {
        return std::holds_alternative< QueryUnsatisfiable >( _data );
    }

    [[nodiscard]] bool is_failure() const
    {
        return std::holds_alternative< QueryFailure >( _data );
    }

    T &value()
    {
        ASSERT( has_value(), "query result has no value" );
        return std::get< T >( _data );
    }

    const T &value() const
    {
        ASSERT( has_value(), "query result has no value" );
        return std::get< T >( _data );
    }

    QueryFailure &failure()
    {
        ASSERT( is_failure(), "query result is not a failure" );
        return std::get< QueryFailure >( _data );
    }

    const QueryFailure &failure() const
    {
        ASSERT( is_failure(), "query result is not a failure" );
        return std::get< QueryFailure >( _data );
    }

private:

    std::variant< T, QueryUnsatisfiable, QueryFailure > _data;
};

} // namespace sala::sym::exec
