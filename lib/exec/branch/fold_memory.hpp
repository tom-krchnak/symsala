#pragma once

#include "core/program.hpp"
#include "exec/mem/memory.hpp"
#include "expr/context.hpp"
#include <limits>
#include <map>
#include <set>

namespace sala::sym::exec::fold
{

using Environment = std::map< u32, Expr >;

class Memory
{
    const Program &_program;
    const State &_state;
    MemoryAccess &_memory;
    Expr::Context &_ctx;

    u32 _function;
    u64 _limit;

    std::vector< std::pair< u64, u64 > > _reads;

  public:

    Memory( const Program &program, const State &state,
            MemoryAccess &memory, Expr::Context &ctx )
        : _program( program )
        , _state( state )
        , _memory( memory )
        , _ctx( ctx )
        , _function( state.frame().loc.func )
        , _limit( program.num_cpu_bits() == 32
            ? u64( std::numeric_limits< u32 >::max() )
            : std::numeric_limits< u64 >::max() )
    {}

    bool record_read( const Expr &address, u64 bytes )
    {
        const auto a = address.numeral_u64();
        if ( !a || bytes > _limit - *a )
            return false;

        _reads.emplace_back( *a, bytes );
        return true;
    }

    opt< Expr > probe( const Expr &address, u64 bytes )
    {
        const auto a = address.numeral_u64();
        if ( !a || bytes > _limit - *a )
            return {};

        const auto value = _memory.probe_load( _state, address, bytes );
        if ( value )
            _reads.emplace_back( *a, bytes );

        return value;
    }

    opt< Expr > read( Descriptor descriptor, u32 id, const Environment &env,
        const std::set< u32 > &unassigned = {} )
    {
        if ( descriptor == Descriptor::LOCAL )
        {
            const auto found = env.find( id );
            if ( found != env.end() )
                return found->second;

            if ( unassigned.contains( id ) )
                return {};

            return probe( _state.frame().local_address( id ),
                _program.locals( _function )[ id ].num_bytes() );
        }

        if ( descriptor == Descriptor::PARAMETER )
        {
            return probe( _state.frame().parameter_address( id ),
                _program.params( _function )[ id ].num_bytes() );
        }

        if ( descriptor == Descriptor::CONSTANT )
        {
            return probe( _state.globals().constants[ id ],
                _program.constants()[ id ].bytes().size() );
        }

        return {};
    }

    bool can_omit_writes( const std::vector< u32 > &writes )
    {
        for ( const auto local : writes )
        {
            const auto &address = _state.frame().local_address( local );
            const auto a = address.numeral_u64();
            const auto bytes = _program.locals( _function )[ local ].num_bytes();
            if ( !a || bytes > _limit - *a )
                return false;

            for ( const auto &[ base, size ] : _reads )
            {
                if ( *a < base + size && base < *a + bytes )
                    return false;
            }

            if ( !_memory.probe_store( _state, address, bytes, _ctx.bv_zero( bytes * 8 ) ) )
                return false;
        }

        return true;
    }
};

} // namespace sala::sym::exec::fold
