#pragma once

#include "exec/terminal.hpp"

#include <array>
#include <cstddef>
#include <map>


namespace sala::sym::exec
{

enum class StateStatus
{
    Running = 0,
    Completed,
    Aborted,
    Covered,
    Infeasible,
    Error,
    Incomplete,

    COUNT,
};

struct TerminalRecord
{
    StateStatus status;
    u64 depth;
    opt< ProgramLocation > location;
    Terminal::Error error;
};

struct RunSummary
{
    u64 states = 0;
    std::map< u32, TerminalRecord > terminals;

    u64 count( StateStatus status ) const
    {
        return _counts[ index( status ) ];
    }

private:

    friend struct StateManager;

    constexpr static u64 status_count = static_cast< u64 >( StateStatus::COUNT );
    std::array< u64, status_count > _counts{};

    static std::size_t index( StateStatus status )
    {
        const auto value = static_cast< std::size_t >( status );
        ASSERT( value < status_count, "invalid execution state status" );

        return value;
    }
};

} // namespace sala::sym::exec
