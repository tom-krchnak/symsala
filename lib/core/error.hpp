#pragma once

#include <source_location>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>


namespace sala::sym
{

namespace exc
{

using loc = std::source_location;

struct Error : std::runtime_error
{
    using base_t = std::runtime_error;

    template< typename... Args >
    explicit Error( loc loc, Args &&... args )
        : base_t( concat( loc, std::forward< Args >( args )... ) )
    {}

private:

    template< typename... Args >
    static std::string concat( loc loc, Args &&... args )
    {
        std::stringstream oss;

        oss << loc.file_name()  << ":"
            << loc.line()       << ":"
            << loc.column()     << "\n\t";

        ( oss << ... << args ) << "\n";

        return oss.str();
    }
};

struct ExecutionFailure : Error
{
    template< typename... Args >
    explicit ExecutionFailure( loc loc, Args &&... args )
        : Error( loc, "executor failed: ", std::forward< Args >( args )... )
    {}
};

struct Unsupported : Error
{
    template< typename... Args >
    explicit Unsupported( loc loc, Args &&... args )
        : Error( loc, "unsupported: ", std::forward< Args >( args )... )
    {}
};

} // namespace exc

[[noreturn]] inline void unreachable()
{
#   if defined(_MSC_VER) && !defined(__clang__)
        __assume(false);
#   else
        __builtin_unreachable();
#   endif
}

} // namespace sala::sym


#define MK_ERROR( NAME, ... ) NAME( ::sala::sym::exc::loc::current() __VA_OPT__(,) __VA_ARGS__ )

#define ASSERT( COND, ... )                                         \
    do                                                              \
    {                                                               \
        const bool cond = ( COND );                                 \
        if ( !cond )                                                \
            throw ERROR( "assert: " __VA_OPT__(,) __VA_ARGS__ );    \
                                                                    \
    } while ( false )


#define       ERROR( ... ) MK_ERROR( ::sala::sym::exc::Error,        __VA_ARGS__ )
#define UNSUPPORTED( ... ) MK_ERROR( ::sala::sym::exc::Unsupported,  __VA_ARGS__ )
#define EXECUTION_FAILURE( ... ) MK_ERROR( ::sala::sym::exc::ExecutionFailure, __VA_ARGS__ )

#define UNREACHABLE() unreachable()
