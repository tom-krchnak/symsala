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

struct Assert : Error
{
    template< typename... Args >
    explicit Assert( loc loc, Args &&... args )
        : Error( loc, "assert: ", std::forward< Args >( args )... )
    {}
};

struct ExecError : Error
{
    template< typename... Args >
    explicit ExecError( loc loc, Args &&... args )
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

template< typename... Args >
[[noreturn]] inline void unreachable( exc::loc loc, Args &&... args )
{
    throw exc::Assert( loc, "unreachable: ", std::forward< Args >( args )... );
}

} // namespace sala::sym


#define MK_ERROR( NAME, ... ) NAME(                                     \
    ::sala::sym::exc::loc::current() __VA_OPT__(,) __VA_ARGS__ )

#define ASSERT( COND, ... )                                             \
    do                                                                  \
    {                                                                   \
        const bool cond = ( COND );                                     \
        if ( !cond )                                                    \
            throw MK_ERROR( ::sala::sym::exc::Assert, __VA_ARGS__ );    \
                                                                        \
    } while ( false )


#define       ERROR( ... ) MK_ERROR( ::sala::sym::exc::Error,        __VA_ARGS__ )
#define UNSUPPORTED( ... ) MK_ERROR( ::sala::sym::exc::Unsupported,  __VA_ARGS__ )
#define  EXEC_ERROR( ... ) MK_ERROR( ::sala::sym::exc::ExecError,    __VA_ARGS__ )

#define UNREACHABLE( ... ) ::sala::sym::unreachable(                    \
    ::sala::sym::exc::loc::current() __VA_OPT__(,) __VA_ARGS__ )
