#pragma once

#include "mem/memory.hpp"


namespace sala::sym::test
{

// Capture the value-independent details of any Step<T>. Owning these details
// also makes inspection safe when a check request receives a temporary step.
struct StepInspection
{
    template< typename T >
    StepInspection( const mem::Memory::Step< T > &step )
        : outcomes( step.size() )
        , guard( step.first.guard )
        , error( step.first.is_error()
            ? opt< mem::Error >{ step.first.error() }
            : opt< mem::Error >{} )
    {}

    u64 outcomes;
    Expr guard;
    opt< mem::Error > error;
};

} // namespace sala::sym::test
