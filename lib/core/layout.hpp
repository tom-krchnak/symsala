#pragma once

#include "core/error.hpp"
#include "core/types.hpp"

#include <limits>


namespace sala::sym
{

namespace detail
{
    template< typename T >
    static constexpr T max_value = std::numeric_limits< T >::max();

} // namespace detail


enum class ByteOrder
{
    TargetDefault,
    Little,
    Big,
};

struct TargetLayout
{
    unsigned ptr_bits = 64;
    ByteOrder byte_order = ByteOrder::Little;

    [[nodiscard]] u64 max() const
    {
        switch ( ptr_bits )
        {
            case 32: return detail::max_value< u32 >;
            case 64: return detail::max_value< u64 >;
            default: UNREACHABLE();
        }
    }
};

} // namespace sala::sym
