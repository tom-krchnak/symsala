#pragma once

#include "exec/frame.hpp"

#include <cstddef>
#include <iterator>
#include <utility>


namespace sala::sym::exec
{

struct FrameStack
{
    FrameStack() = default;
    FrameStack( const FrameStack &other )
        : _current( other._current
            ? make_ptr< Frame >( *other._current ) : nullptr )
        , _callers( other._callers )
    {}

    FrameStack( FrameStack && ) noexcept = default;
    FrameStack &operator=( FrameStack && ) noexcept = default;

    FrameStack &operator=( const FrameStack &other )
    {
        if ( this != &other )
        {
            FrameStack copy( other );
            _current.swap( copy._current );
            std::swap( _callers, copy._callers );
        }

        return *this;
    }

    bool empty() const noexcept
    {
        return !_current;
    }

    std::size_t size() const noexcept
    {
        return empty() ? 0 : _callers.size() + 1;
    }

    Frame &back()
    {
        ASSERT( !empty(), "frame stack is empty" );
        return *_current;
    }

    const Frame &back() const
    {
        ASSERT( !empty(), "frame stack is empty" );
        return *_current;
    }

    const Frame &front() const
    {
        return _callers.empty() ? back() : _callers.front();
    }

    const Frame &operator[]( std::size_t index ) const
    {
        ASSERT( index < size(), "frame index is out of bounds" );
        return index == _callers.size() ? back() : _callers[ index ];
    }

    void push_back( Frame frame )
    {
        if ( _current )
        {
            _callers.push_back( *_current );
            *_current = std::move( frame );
        }
        else
            _current = make_ptr< Frame >( std::move( frame ) );
    }

    void pop_back()
    {
        ASSERT( !empty(), "frame stack is empty" );
        if ( _callers.empty() )
        {
            _current.reset();
            return;
        }

        auto restored = _callers.back();
        _callers.truncate( _callers.size() - 1 );
        *_current = std::move( restored );
    }

    void clear() noexcept
    {
        _current.reset();
        _callers.clear();
    }

    struct const_reverse_iterator
    {
        using iterator_category = std::forward_iterator_tag;
        using value_type = Frame;
        using difference_type = std::ptrdiff_t;
        using pointer = const Frame *;
        using reference = const Frame &;

        const FrameStack *owner = nullptr;
        std::size_t index = 0;

        reference operator*() const { return ( *owner )[ index - 1 ]; }
        pointer operator->() const { return &**this; }
        const_reverse_iterator &operator++() { --index; return *this; }
        const_reverse_iterator operator++( int )
            { auto old = *this; ++*this; return old; }
        bool operator==( const const_reverse_iterator & ) const = default;
    };

    const_reverse_iterator rbegin() const { return { this, size() }; }
    const_reverse_iterator rend() const { return { this, 0 }; }

private:

    ptr< Frame > _current;
    util::Chunked< Frame, 32 > _callers;
};

} // namespace sala::sym::exec
