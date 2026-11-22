#include "mem/memory.hpp"
#include "mem/storage.hpp"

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

ptr< Memory > make_memory( const sala::Program &program,
    const ExecConfig &, Expr::Context &context )
{
    const unsigned ptr_bits = program.num_cpu_bits();
    if ( ptr_bits != 32 && ptr_bits != 64 )
        throw UNSUPPORTED( "mem: program pointer width: ", ptr_bits );

    return make_ptr< Memory >( context, TargetLayout{ .ptr_bits = ptr_bits } );
}

} // namespace sala::sym
