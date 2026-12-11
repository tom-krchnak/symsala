#include "mem/memory.hpp"
#include "mem/ops/ops.hpp"
#include "mem/data.hpp"

namespace sala::sym::mem
{

Memory::Memory( Expr::Context &context, TargetLayout layout )
    : _context( context )
    , _layout( layout )
{}

Expr Memory::null_ptr() const
{
    return _context.bv_zero( _layout.ptr_bits );
}

State Memory::initial() const
{
    return State( make_ptr< mem::Data >( _context, _layout ) );
}

Memory::Step< Allocation > Memory::allocate(
    State &&state, const AllocRequest &request ) const
{
    return mem::ops::allocate( _context, _layout, std::move( state ), request );
}

namespace
{

template< typename Address, typename MakeAddress >
bool allocate_batch( const Memory &memory, State &state, mem::ScopeId scope,
    view< u64 > sizes, std::vector< Address > &addresses, MakeAddress make_address )
{
    if ( !scope || memory_data( std::as_const( state ) ).allocator.is_symbolic() )
        return false;

    auto snapshot = memory.fork( state );
    auto &allocator = memory_data( snapshot ).allocator;

    std::vector< Address > bases;
    bases.reserve( sizes.size() );

    const AllocRequest request
    {
        .duration = StorageDuration::Stack,
        .scope = scope
    };

    for ( const auto size : sizes )
    {
        if ( size > memory.layout().max() )
            return false;

        const auto placement = allocator.allocate( memory.layout(), request, size );
        if ( !placement.has_value() )
            return false;

        const u64 base = placement.value().base;
        bases.push_back( make_address( base ) );
    }

    state = std::move( snapshot );
    addresses = std::move( bases );

    return true;
}

} // namespace

bool Memory::allocate_stack_batch( State &state, mem::ScopeId scope,
    view< u64 > sizes, std::vector< Expr > &addresses ) const
{
    return allocate_batch( *this, state, scope, sizes, addresses,
        [ & ]( u64 base ) { return _context.bv_val( base, _layout.ptr_bits ); } );
}

bool Memory::allocate_stack_batch( State &state, mem::ScopeId scope,
    view< u64 > sizes, std::vector< u64 > &addresses ) const
{
    return allocate_batch( *this, state, scope, sizes, addresses,
        []( u64 base ) { return base; } );
}

Memory::Step< Unit > Memory::deallocate( State &&state, const Pointer &pointer ) const
{
    return mem::ops::deallocate( _context, _layout, std::move( state ), pointer );
}

Memory::Step< Pointer > Memory::reallocate( State &&state,
    const Pointer &pointer, const Extent &extent ) const
{
    return mem::ops::reallocate( _context, _layout, std::move( state ), pointer, extent );
}

Memory::Step< Value > Memory::load( State &&state,
    const Pointer &pointer, const LoadSpec &spec, view< Expr > path ) const
{
    return mem::ops::load( _context, _layout, std::move( state ),
        pointer, spec, path );
}

opt< Value > Memory::try_load_native( const State &state,
    const Pointer &pointer, const LoadSpec &spec ) const
{
    const auto &access = spec.access;
    const bool unsupported_access = !spec.enable.identical( _context.TRUE )
        || !pointer.valid() || &pointer.ctx() != &_context || !pointer.is_bv()
        || pointer.width() != _layout.ptr_bits || access.kind != AccessKind::Read
        || access.byte_extent == 0 || access.byte_extent > 8
        || access.value_bits != access.byte_extent * 8
        || access.alignment != 1 || access.byte_order != ByteOrder::TargetDefault
        || access.sub_byte != SubBytePolicy::ByteMultiple;

    if ( unsupported_access )
        return {};

    const auto address = pointer.numeral_u64();
    if ( !address )
        return {};

    const auto &data = memory_data( state );
    const bool unsupported_storage = !data.allocator.is_concrete()
        || data.storage.is_array() || data.allocator.check_access( *address,
            access.byte_extent, AccessKind::Read );

    if ( unsupported_storage )
        return {};

    const auto value = data.storage.read_native( *address, access.byte_extent );
    if ( !value )
        return {};

    return _context.bv_val( *value, access.value_bits );
}

Memory::Step< Unit > Memory::store( State &&state, const Pointer &pointer,
    const Value &value, const StoreSpec &spec, view< Expr > path ) const
{
    return mem::ops::store( _context, _layout, std::move( state ),
        pointer, value, spec, path );
}

Memory::Step< Unit > Memory::initialize_bytes(
    State &&state, const Pointer &pointer, view< u8 > bytes ) const
{
    return mem::ops::initialize_bytes( _context, _layout,
        std::move( state ), pointer, bytes );
}

Memory::Step< Unit > Memory::copy( State &&state, const Pointer &dst,
    const Pointer &src, const Extent &extent, OverlapPolicy overlap ) const
{
    return mem::ops::copy( _context, _layout, std::move( state ),
        dst, src, extent, overlap );
}

Memory::Step< Unit > Memory::fill( State &&state, const Pointer &dst,
    const ByteValue &value, const Extent &extent ) const
{
    return mem::ops::fill( _context, _layout, std::move( state ), dst, value, extent );
}

Memory::Step< Unit > Memory::symbolize( State &&state, const Pointer &dst,
    const Extent &extent ) const
{
    return mem::ops::symbolize( _context, _layout, std::move( state ), dst, extent );
}

State Memory::retire_scope( State &&state, mem::ScopeId scope ) const
{
    mem::memory_data( state ).allocator.retire_scope( scope );
    return std::move( state );
}

} // namespace sala::sym::mem
