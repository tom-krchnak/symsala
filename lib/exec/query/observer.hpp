#pragma once

#include "expr/expr.hpp"

#include <string_view>


namespace sala::sym::exec
{

enum class QueryKind
{
    MayBeTrue,
    BranchArm,
    GetValue,
    GetValues,
};

enum class QueryOutcome
{
    True,
    False,
    Values,
    Unsatisfiable,
    Unknown,
    Timeout,
    Unsupported,
    Failure,
};

struct QueryToken
{
    u64 id = 0;
    bool start_recorded = false;
};

struct QueryObservation
{
    QueryKind kind;
    QueryOutcome outcome;
    view< Expr > terms;
    u64 assumptions;
    u64 elapsed_ns;
    std::string_view reason;
    QueryToken token;
};

struct QueryObserver
{
    virtual ~QueryObserver() = default;

    virtual QueryToken query_started( QueryKind, view< Expr >, u64 ) noexcept
    {
        return {};
    }

    virtual void query( const QueryObservation & ) noexcept = 0;
};

} // namespace sala::sym::exec
