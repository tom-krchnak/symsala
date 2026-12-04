#include "exec/frame_bindings.hpp"
#include "core/error.hpp"
#include "expr/context.hpp"

#include <algorithm>


namespace sala::sym::exec
{

FrameBindings::FrameBindings( const FrameBindings &other )
{
    _locals = other._locals;
    _params = other._params;
    _bases = other._bases;
    _base_params = other._base_params;
    _anchor = other._anchor;
}

FrameBindings &FrameBindings::operator=( const FrameBindings &other )
{
    if ( this != &other )
    {
        FrameBindings copy( other );
        _locals.swap( copy._locals );
        _params.swap( copy._params );
        _bases.swap( copy._bases );
        _base_params = copy._base_params;
        _anchor = std::move( copy._anchor );
    }

    return *this;
}

void FrameBindings::reserve( u64 parameters, u64 locals )
{
    _params.reserve( parameters );
    _locals.reserve( locals );
}

void FrameBindings::add_local( Expr address )
{
    ASSERT( address.valid(), "invalid local address binding" );
    _locals.push_back( std::move( address ) );
}

void FrameBindings::add_parameter( Expr address )
{
    ASSERT( address.valid(), "invalid parameter address binding" );
    _params.push_back( std::move( address ) );
}

void FrameBindings::set_local( u64 index, Expr address )
{
    ASSERT( address.valid(), "invalid local address binding" );
    _locals.at( index ) = std::move( address );
}

void FrameBindings::bind_concrete( std::vector< u64 > bases,
    u64 parameters, Expr anchor )
{
    ASSERT( _locals.empty() && _params.empty() && !_anchor.valid(),
        "concrete bindings must be initialized before publication" );
    ASSERT( parameters <= bases.size() && anchor.valid() && anchor.is_bv()
        && anchor.width() <= 64, "invalid concrete address bindings" );
    ASSERT( _params.capacity() >= parameters
        && _locals.capacity() >= bases.size() - parameters,
        "concrete binding caches must be reserved before allocation" );

    _params.resize( parameters );
    _locals.resize( bases.size() - parameters );
    _base_params = parameters;
    _bases = std::move( bases );
    _anchor = std::move( anchor );
}

const Expr &FrameBindings::address( std::vector< Expr > &cache,
    u64 index, u64 offset ) const
{
    auto &result = cache.at( index );
    if ( !result.valid() )
    {
        ASSERT( _anchor.valid(), "missing address binding context" );
        result = _anchor.ctx().bv_val( _bases.at( offset + index ), _anchor.width() );
    }

    return result;
}

const Expr &FrameBindings::local_address( u64 index ) const
{
    if ( !_anchor.valid() )
        return _locals.at( index );

    return address( _locals, index, _base_params );
}

const Expr &FrameBindings::parameter_address( u64 index ) const
{
    if ( !_anchor.valid() )
        return _params.at( index );

    return address( _params, index, 0 );
}

void FrameBindings::materialize( std::vector< Expr > &cache, u64 offset ) const
{
    if ( !_anchor.valid() )
        return;

    for ( u64 i = 0; i < cache.size(); ++i )
        address( cache, i, offset );
}

const std::vector< Expr > &FrameBindings::locals() const
{
    materialize( _locals, _base_params );
    return _locals;
}

const std::vector< Expr > &FrameBindings::params() const
{
    materialize( _params, 0 );
    return _params;
}

u64 FrameBindings::materialized_count() const
{
    const auto valid = []( const Expr &value ) { return value.valid(); };
    return std::count_if( _locals.begin(), _locals.end(), valid )
        + std::count_if( _params.begin(), _params.end(), valid );
}

} // namespace sala::sym::exec
