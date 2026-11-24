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
    const Pointer &pointer, const LoadSpec &spec ) const
{
    return mem::ops::load( _context, _layout, std::move( state ), pointer, spec );
}

Memory::Step< Unit > Memory::store( State &&state, const Pointer &pointer,
    const Value &value, const StoreSpec &spec ) const
{
    return mem::ops::store( _context, _layout, std::move( state ), pointer, value, spec );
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

namespace sala::sym
{

ptr< mem::Memory > make_memory( const sala::Program &program,
    const ExecConfig &, Expr::Context &context )
{
    const unsigned ptr_bits = program.num_cpu_bits();
    if ( ptr_bits != 32 && ptr_bits != 64 )
        throw UNSUPPORTED( "mem: program pointer width: ", ptr_bits );

    return make_ptr< mem::Memory >( context, TargetLayout{ .ptr_bits = ptr_bits } );
}

} // namespace sala::sym
