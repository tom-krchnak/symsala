#pragma once

#include <iterator>


namespace sala::sym::util
{

template< typename Range >
struct reversed
{
    explicit constexpr reversed( Range &range ) : _range( range ) {}
    reversed( Range && ) = delete;

    constexpr auto begin() const { return std::rbegin( _range ); }
    constexpr auto end() const { return std::rend( _range ); }

private:

    Range &_range;
};

} // namespace sala::sym::util
