#pragma once

#include <cassert>
#include <concepts>
#include <string>
#include <utility>
#include <variant>

namespace sala::sym::util
{

template< typename E >
struct unexpected
{
    unexpected( const E &error )
        : error( error )
    {}

    unexpected( E &&error )
        : error( std::move( error ) )
    {}

    unexpected( const unexpected &other )
        : error( other.error )
    {}

    unexpected( unexpected &&other )
        : error( std::move( other.error ) )
    {}

    E error;
};

template< typename E >
unexpected( E ) -> unexpected< E >;

template<typename T, typename E>
struct expected
{
    expected( const T &value )
        : _data( value )
    {}

    expected( T &&value )
        : _data( std::move( value ) )
    {}

    template< typename G >
        requires std::constructible_from< E, const G & >
    expected( const unexpected< G > &error )
        : _data( std::in_place_type< E >, error.error )
    {}

    template< typename G >
        requires std::constructible_from< E, G && >
    expected( unexpected< G > &&error )
        : _data( std::in_place_type< E >, std::move( error.error ) )
    {}

    [[nodiscard]] bool has_value() const
    {
        return std::holds_alternative< T >( _data );
    }

    explicit operator bool() const
    {
        return has_value();
    }

    T &value()
    {
        assert( has_value() );
        return std::get< T >( _data );
    }

    const T &value() const
    {
        assert( has_value() );
        return std::get< T >( _data );
    }

    E &error()
    {
        assert( !has_value() );
        return std::get< E >( _data );
    }

    const E &error() const
    {
        assert( !has_value() );
        return std::get< E >( _data );
    }

private:

    std::variant< T, E > _data;
};

} // namespace sala::sym::util
