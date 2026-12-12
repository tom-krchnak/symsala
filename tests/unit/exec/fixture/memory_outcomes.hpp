#pragma once

#include "framework.hpp"
#include "exec/mem/memory.hpp"

#include <utility>


namespace sala::sym::test
{

template< typename T >
const exec::MemoryOutcome< T > &single_memory_success(
    const exec::MemoryOutcomes< T > &arms )
{
    SYMSALA_CHECK_EQUAL( {
        .actual = arms.size(),
        .expected = 1u,
    } );
    const auto &arm = arms.front();
    if ( !arm.result.has_value() )
        throw ERROR( arm.result.error().reason() );

    return arm;
}

template< typename T >
const exec::MemoryOutcome< T > &single_memory_success(
    const exec::MemoryOutcomes< T > && ) = delete;

template< typename T >
T memory_value( exec::MemoryOutcomes< T > arms )
{
    single_memory_success( arms );
    return std::move( arms.front().result.value() );
}

} // namespace sala::sym::test
