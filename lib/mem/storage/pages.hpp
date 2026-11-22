#pragma once

#include "expr/expr.hpp"

#include <array>
#include <map>
#include <memory>
#include <variant>

namespace sala::sym::mem
{

struct SparsePageStorage
{
    using Byte = std::variant< std::monostate, u8, Expr >;
    static constexpr u64 page_size = 256;

    const Byte &read( u64 address ) const
    {
        const auto found = _pages.find( address / page_size );
        if ( found != _pages.end() )
            return ( *found->second )[ address % page_size ];
        static const Byte empty;
        return empty;
    }

    Byte &write( u64 address )
    {
        auto &page = _pages[ address / page_size ];
        if ( !page )
            page = std::make_shared< Page >();
        else if ( !page.unique() )
            page = std::make_shared< Page >( *page );
        return ( *page )[ address % page_size ];
    }

private:

    using Page = std::array< Byte, page_size >;
    std::map< u64, std::shared_ptr< Page > > _pages;
};

} // namespace sala::sym::mem
