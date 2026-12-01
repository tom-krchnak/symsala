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

struct QueryObservation
{
    QueryKind kind;
    QueryOutcome outcome;
    view< Expr > terms;
    u64 assumptions;
    u64 elapsed_ns;
    std::string_view reason;
};

struct QueryObserver
{
    virtual ~QueryObserver() = default;

    virtual void query( const QueryObservation & ) noexcept = 0;
};

} // namespace sala::sym::exec
