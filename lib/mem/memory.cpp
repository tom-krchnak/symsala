#include "mem/memory.hpp"
#include "mem/storage.hpp"
#include "expr/context.hpp"

namespace sala::sym
{

Memory::Memory( Expr::Context &context, TargetLayout layout )
    : _context( context )
    , _layout( layout )
{}

Memory::State Memory::initial() const
{
    return State( make_ptr< mem::Data >() );
}

Memory::Step< Memory::AllocResult > Memory::allocate( State &&, const AllocRequest & ) const
{
    return Step< AllocResult >::incomplete( _context.bool_val( true ),
        mem::IncompleteReason::Unsupported, "memory allocation is not implemented" );
}

Memory::Step< Memory::Value > Memory::load( State &&, const Pointer &, const LoadSpec & ) const
{
    return Step< Value >::incomplete( _context.bool_val( true ),
        mem::IncompleteReason::Unsupported, "memory load is not implemented" );
}

Memory::Step< Unit > Memory::store( State &&, const Pointer &, const Value &, const StoreSpec & ) const
{
    return Step< Unit >::incomplete( _context.bool_val( true ),
        mem::IncompleteReason::Unsupported, "memory store is not implemented" );
}

ptr< Memory > make_memory( const sala::Program &program,
    const ExecConfig &, Expr::Context &context )
{
    const unsigned ptr_bits = program.num_cpu_bits();
    if ( ptr_bits != 32 && ptr_bits != 64 )
        throw UNSUPPORTED( "mem: program pointer width: ", ptr_bits );

    return make_ptr< Memory >( context, TargetLayout{ .ptr_bits = ptr_bits } );
}

} // namespace sala::sym
