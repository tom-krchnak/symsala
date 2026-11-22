#pragma once

#include "core/error.hpp"
#include "core/types.hpp"

namespace sala::sym::expr
{

struct Context;

enum class Kind : u8
{
    Bool,
    BV,
    Float,
    RoundingMode,
    Array,
};

struct Sort
{
    [[nodiscard]] constexpr Context &ctx() const
    {
        return *_ctx;
    }

    [[nodiscard]] constexpr Kind kind() const noexcept
    {
        return _kind;
    }

    [[nodiscard]] constexpr u32 width() const
    {
        ASSERT( kind() == Kind::BV || kind() == Kind::Float );
        return _width;
    }

    [[nodiscard]] constexpr u32 exponent_width() const
    {
        ASSERT( kind() == Kind::Float );
        return _exponent_width;
    }

    [[nodiscard]] constexpr u32 significand_width() const
    {
        ASSERT( kind() == Kind::Float );
        return _width - _exponent_width;
    }

    [[nodiscard]] constexpr u32 index_width() const
    {
        ASSERT( kind() == Kind::Array );
        return _index_width;
    }

    [[nodiscard]] constexpr Kind elem_kind() const
    {
        ASSERT( kind() == Kind::Array );
        return _elem_kind;
    }

    [[nodiscard]] constexpr u32 elem_width() const
    {
        ASSERT( kind() == Kind::Array );
        return _width;
    }

    friend bool operator ==( const Sort &, const Sort & ) = default;

private:

    Context *_ctx;

    Kind _kind;
    Kind _elem_kind;

    u32 _width;

    u16 _exponent_width;
    u16 _index_width;


    constexpr Sort( Context *ctx, Kind kind, u32 width = 0,
            u32 exp = 0, u32 index = 0, Kind elem = Kind::Bool )
        : _ctx( ctx )
        , _kind( kind )
        , _elem_kind( elem )
        , _width( width )
        , _exponent_width( exp )
        , _index_width( index )
    {}

    friend struct Context;
};

} // namespace sala::sym::expr
