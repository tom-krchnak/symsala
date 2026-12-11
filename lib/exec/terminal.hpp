#pragma once

#include "core/program.hpp"
#include "expr/expr.hpp"
#include "mem/error.hpp"

#include <string>
#include <utility>
#include <variant>


namespace sala::sym::exec
{

struct ProgramError
{
    std::string reason;
};

struct Terminal
{
    struct Error
    {
        Error( ProgramError error )
            : _data( std::move( error ) )
        {}

        Error( mem::Error error )
            : _data( std::move( error ) )
        {}

        Error( mem::Fault fault )
            : Error( mem::Error( std::move( fault ) ) )
        {}

        Error( mem::Incomplete incomplete )
            : Error( mem::Error( std::move( incomplete ) ) )
        {}

        [[nodiscard]] bool is_program_error() const
        {
            return std::holds_alternative< ProgramError >( _data );
        }

        [[nodiscard]] bool is_fault() const
        {
            return !is_program_error() && memory_error().is_fault();
        }

        [[nodiscard]] bool is_incomplete() const
        {
            return !is_program_error() && memory_error().is_incomplete();
        }

        const ProgramError &program_error() const
        {
            ASSERT( is_program_error(), "terminal error is not a program error" );
            return std::get< ProgramError >( _data );
        }

        const mem::Fault &fault() const
        {
            return memory_error().fault();
        }

        const mem::Incomplete &incomplete() const
        {
            return memory_error().incomplete();
        }

        const std::string &reason() const
        {
            return is_program_error()
                ? program_error().reason
                : memory_error().reason();
        }

    private:

        const mem::Error &memory_error() const
        {
            ASSERT( !is_program_error(), "terminal error is not a memory error" );
            return std::get< mem::Error >( _data );
        }

        std::variant< ProgramError, mem::Error > _data;
    };

    Expr guard;
    opt< ProgramLocation > location;
    Error error;
};

} // namespace sala::sym::exec
