#pragma once

#include "expr/expr.hpp"

#include <utility>
#include <variant>
#include <vector>


namespace sala::sym::exec
{

enum class StringKind
{
    Memcmp,
    Strlen,
    Strchr,
    Strrchr,
    Strcmp,
    Strncmp,
    Strstr,
};

struct StringScan
{
    StringKind kind;

    Expr destination;
    Expr left;
    Expr right;
    Expr length;
    Expr character;
    Expr result;

    u64 offset = 0;
    u64 matched = 0;
};

enum class CopyKind
{
    Strcpy,
    Strncpy,
};

enum class CopyPhase
{
    Read,
    Check,
    Write,
};

struct CopyScan
{
    CopyKind kind;

    Expr destination;
    Expr target;
    Expr source;
    Expr length;

    u64 offset = 0;
    u64 source_bytes = 0;
    CopyPhase phase = CopyPhase::Read;
};

enum class PrintKind
{
    Puts,
    Printf,
};

enum class PrintPhase
{
    Format,
    Conversion,
    String,
};

struct PrintScan
{
    PrintKind kind;

    Expr destination;
    Expr text;
    Expr count;
    std::vector< Expr > arguments;

    u64 offset = 0;
    std::size_t next_argument = 2;
    u64 string_offset = 0;
    PrintPhase phase = PrintPhase::Format;
};

struct ExternalOperation
{
    explicit ExternalOperation( StringScan scan )
        : _scan( std::move( scan ) )
    {}
    explicit ExternalOperation( CopyScan scan )
        : _scan( std::move( scan ) )
    {}
    explicit ExternalOperation( PrintScan scan )
        : _scan( std::move( scan ) )
    {}

    bool is_string() const { return std::holds_alternative< StringScan >( _scan ); }
    bool is_copy() const { return std::holds_alternative< CopyScan >( _scan ); }
    bool is_print() const { return std::holds_alternative< PrintScan >( _scan ); }

    StringScan &string_scan()
    {
        ASSERT( is_string(), "external operation is not a string scan" );
        return std::get< StringScan >( _scan );
    }

    const StringScan &string_scan() const
    {
        ASSERT( is_string(), "external operation is not a string scan" );
        return std::get< StringScan >( _scan );
    }

    CopyScan &copy_scan()
    {
        ASSERT( is_copy(), "external operation is not a copy scan" );
        return std::get< CopyScan >( _scan );
    }

    const CopyScan &copy_scan() const
    {
        ASSERT( is_copy(), "external operation is not a copy scan" );
        return std::get< CopyScan >( _scan );
    }

    PrintScan &print_scan()
    {
        ASSERT( is_print(), "external operation is not a print scan" );
        return std::get< PrintScan >( _scan );
    }

    const PrintScan &print_scan() const
    {
        ASSERT( is_print(), "external operation is not a print scan" );
        return std::get< PrintScan >( _scan );
    }

    const Expr &destination() const
    {
        return std::visit( []( const auto &scan ) -> const Expr &
            { return scan.destination; }, _scan );
    }

    u64 &offset()
    {
        return std::visit( []( auto &scan ) -> u64 &
            { return scan.offset; }, _scan );
    }

    const u64 &offset() const
    {
        return std::visit( []( const auto &scan ) -> const u64 &
            { return scan.offset; }, _scan );
    }

private:

    std::variant< StringScan, CopyScan, PrintScan > _scan;
};

} // namespace sala::sym::exec
