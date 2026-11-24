#pragma once

#include "expr/expr.hpp"

#include <utility>
#include <variant>


namespace sala::sym::mem
{

enum class ByteKind
{
    Empty,
    Concrete,
    Symbolic,
};

struct Byte
{
    Byte() = default;

    Byte( u8 value )
        : _data( value )
    {}

    Byte( Expr value )
        : _data( std::move( value ) )
    {
        ASSERT( symbolic().valid() && symbolic().is_bv() && symbolic().width() == 8,
            "symbolic byte must be an 8-bit bitvector" );
    }

    [[nodiscard]] ByteKind kind() const
    {
        if ( is_empty() )
            return ByteKind::Empty;
        if ( is_concrete() )
            return ByteKind::Concrete;
        if ( is_symbolic() )
            return ByteKind::Symbolic;

        UNREACHABLE();
    }

    [[nodiscard]] bool is_empty() const
    {
        return std::holds_alternative< std::monostate >( _data );
    }

    [[nodiscard]] bool is_concrete() const
    {
        return std::holds_alternative< u8 >( _data );
    }

    [[nodiscard]] bool is_symbolic() const
    {
        return std::holds_alternative< Expr >( _data );
    }

    u8 concrete() const
    {
        ASSERT( is_concrete(), "byte is not concrete" );
        return std::get< u8 >( _data );
    }

    const Expr &symbolic() const
    {
        ASSERT( is_symbolic(), "byte is not symbolic" );
        return std::get< Expr >( _data );
    }

private:

    std::variant< std::monostate, u8, Expr > _data;
};

} // namespace sala::sym::mem
