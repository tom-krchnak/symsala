#pragma once

#include "framework.hpp"

#include <array>
#include <iterator>
#include <ranges>
#include <sstream>
#include <tuple>
#include <type_traits>
#include <utility>


namespace sala::sym::test
{

inline constexpr std::array pointer_widths = { 32u, 64u };

namespace detail
{

template< typename Value >
void combination_label( std::ostream &out, const Value &value, std::size_t ordinal )
{
    if constexpr ( requires { bool( value.valid() ); } )
    {
        if ( !value.valid() )
        {
            out << "<invalid>";
            return;
        }
    }
    if constexpr ( requires { out << value; } )
        out << value;
    else if constexpr ( std::is_enum_v< Value > )
        out << +static_cast< std::underlying_type_t< Value > >( value );
    else if constexpr ( requires { out << value.name; } )
        out << value.name;
    else if constexpr ( requires { out << value.suffix; } )
        out << value.suffix;
    else
        out << "case " << ordinal;
}

} // namespace detail

template< std::ranges::forward_range... Views >
class Combinations : public std::ranges::view_interface< Combinations< Views... > >
{
    std::tuple< Views... > _ranges;

    template< bool Const >
    class Iterator
    {
        using Owner = std::conditional_t< Const, const Combinations, Combinations >;
        template< typename View >
        using Range = std::conditional_t< Const, const View, View >;

        Owner *_owner = nullptr;
        std::tuple< std::ranges::iterator_t< Range< Views > >... > _current{};
        bool _done = true;

        template< std::size_t Count >
        constexpr void advance()
        {
            if constexpr ( Count == 0 )
                _done = true;
            else
            {
                auto &current = std::get< Count - 1 >( _current );
                auto &range = std::get< Count - 1 >( _owner->_ranges );
                ++current;

                if ( current == std::ranges::end( range ) )
                {
                    current = std::ranges::begin( range );
                    advance< Count - 1 >();
                }
            }
        }

    public:

        using value_type = std::tuple< std::ranges::range_value_t< Range< Views > >... >;
        using reference = std::tuple< std::ranges::range_reference_t< Range< Views > >... >;
        using difference_type = std::ptrdiff_t;
        using iterator_concept = std::input_iterator_tag;

        Iterator() = default;

        constexpr explicit Iterator( Owner &owner ) : _owner( &owner )
        {
            std::apply( [ & ]( auto &...ranges )
            {
                _current = { std::ranges::begin( ranges )... };
                _done = ( std::ranges::empty( ranges ) || ... || false );
            }, owner._ranges );
        }

        constexpr reference operator*() const
        {
            return std::apply( []( const auto &...current )
            {
                return reference( *current... );
            }, _current );
        }

        constexpr Iterator &operator++()
        {
            advance< sizeof...( Views ) >();
            return *this;
        }

        constexpr void operator++( int ) { ++*this; }

        friend constexpr bool operator==(
            const Iterator &it, std::default_sentinel_t )
        {
            return it._done;
        }
    };

public:

    constexpr explicit Combinations( Views...ranges )
        : _ranges( std::move( ranges )... )
    {}

    constexpr auto begin() { return Iterator< false >( *this ); }
    constexpr auto begin() const
        requires ( std::ranges::forward_range< const Views > && ... )
    {
        return Iterator< true >( *this );
    }
    constexpr auto end() const { return std::default_sentinel; }
};

template< std::ranges::viewable_range... Ranges >
    requires ( std::ranges::forward_range< Ranges > && ... )
constexpr auto combinations( Ranges &&...ranges )
{
    return Combinations< std::views::all_t< Ranges >... >(
        std::views::all( std::forward< Ranges >( ranges ) )... );
}

template< std::ranges::range Cases, typename Callback >
void for_subtests( Cases &&cases, Callback &&callback )
{
    std::size_t ordinal = 0;
    for ( auto values : cases )
    {
        std::ostringstream label;
        label << std::boolalpha << '(';
        bool first = true;
        std::apply( [ & ]( const auto &...value )
        {
            ( ( label << ( std::exchange( first, false ) ? "" : ", " ),
                detail::combination_label( label, value, ordinal ) ), ... );
        }, values );

        label << ')';
        subtest( label.str(), [ & ] { std::apply( callback, values ); } );
        ++ordinal;
    }
}

} // namespace sala::sym::test
