#include "search/finite/machine.hpp"

#include <algorithm>

namespace sala::sym::finite::detail
{

void Machine::enter( u32 f )
{
    const auto &frame = functions[ f ];
    std::fill( values.begin() + frame.base, values.begin() + frame.end, undefined );
    fn = f;
    pc = frame.blocks.front();
}

u32 Machine::pointee( u32 operand ) const
{
    const auto v = values[ operand ];
    require( v >= pointer );
    require( v - pointer < values.size() );
    return v - pointer;
}

u64 Machine::binary( const Step &s ) const
{
    const auto left = values[ s.arg[ 1 ] ], right = values[ s.arg[ 2 ] ];
    require( left < pointer );
    require( right < pointer );

    const auto bits = 8 * bytes[ s.arg[ 1 ] ];
    const auto modulus = int64_t{ 1 } << bits;
    const auto integer = [ & ]( u64 v ) -> int64_t
    {
        return s.sign && v >= u64( modulus / 2 )
            ? int64_t( v ) - modulus : int64_t( v );
    };

    const auto a = integer( left ), b = integer( right );
    int64_t v;
    switch ( s.op )
    {
        case Opcode::EQUAL:
            return a == b;
        case Opcode::UNEQUAL:
            return a != b;
        case Opcode::LESS:
            return a < b;
        case Opcode::LESS_EQUAL:
            return a <= b;
        case Opcode::GREATER:
            return a > b;
        case Opcode::GREATER_EQUAL:
            return a >= b;
        case Opcode::ADD:
            v = a + b;
            break;
        case Opcode::SUB:
            v = a - b;
            break;
        case Opcode::MUL:
        {
            if ( !s.sign )
                return ( left * right ) & ( modulus - 1 );

            v = a * b;
            break;
        }
        case Opcode::DIV:
        case Opcode::REM:
        {
            require( b != 0 );
            const bool division_overflows = s.sign && a == -modulus / 2 && b == -1;
            require( !division_overflows );
            v = s.op == Opcode::DIV ? a / b : a % b;
            break;
        }
        default:
            throw Decline{};
    }

    if ( s.sign )
    {
        require( v >= -modulus / 2 );
        require( v < modulus / 2 );
    }

    return u64( v ) & ( modulus - 1 );
}

Machine::Stop Machine::run()
{
    for ( ;; )
    {
        require( result.instructions < Limits::max_executed_instructions );
        if ( !( ++result.instructions % Limits::clock_check_interval ) )
            require( Clock::now() < deadline );

        const auto &s = code[ pc++ ];
        const auto [ a, b, c, d, e ] = s.arg;
        switch ( s.op )
        {
            case Opcode::ADDRESS:
                values[ a ] = pointer + b;
                break;
            case Opcode::COPY:
                require( values[ b ] < pointer );
                values[ a ] = values[ b ];
                break;
            case Opcode::LOAD:
            {
                const auto k = pointee( b );
                require( bytes[ k ] == bytes[ a ] );
                require( values[ k ] < pointer );
                values[ a ] = values[ k ];
                break;
            }
            case Opcode::STORE:
            {
                const auto k = pointee( a );
                require( k >= constants );
                require( bytes[ k ] == bytes[ b ] );
                require( values[ b ] < pointer );
                values[ k ] = values[ b ];
                break;
            }
            case Opcode::BRANCH:
                require( values[ a ] < pointer );
                pc = values[ a ] ? s.yes : s.no;
                break;
            case Opcode::JUMP:
                pc = s.no;
                break;
            case Opcode::HALT:
                return End;
            case Opcode::RET:
            {
                if ( callers.empty() )
                    return End;

                std::tie( fn, pc ) = callers.back();
                callers.pop_back();
                break;
            }
            case Opcode::CALL:
            {
                for ( u32 j = 1; j < s.count; ++j )
                    require( values[ s.arg[ j ] ] != undefined );

                if ( a == target_fn )
                    return Target;

                if ( a == input_fn )
                {
                    const auto k = pointee( b );
                    const auto main = p.entry_index();
                    require( callers.empty() );
                    require( fn == main );
                    require( k >= functions[ main ].base + p.params( main ).size() );
                    require( k < boundary_end );
                    require( bytes[ k ] * 8 == input_info( type, p.num_cpu_bits() ).width );
                    require( destination == absent || destination == k );
                    destination = k;
                    return Boundary;
                }

                if ( p.function( a ).is_external() )
                    return End;

                require( fn != a );
                require( callers.size() < Limits::max_callers );
                for ( const auto &caller : callers )
                    require( caller.first != a );

                callers.emplace_back( fn, pc );
                enter( a );
                for ( u32 j = 1; j < s.count; ++j )
                    values[ functions[ a ].base + j - 1 ] = values[ s.arg[ j ] ];

                break;
            }
            default:
                values[ a ] = binary( s );
                break;
        }
    }
}

void Machine::discover_domain()
{
    u32 pos = site + 1;
    const auto locals = functions[ fn ].base + p.params( fn ).size();

    for ( unsigned count = 0; count < Limits::max_domain_steps; ++count )
    {
        const auto &s = code[ pos++ ];
        const auto [ a, b, c, d, e ] = s.arg;
        if ( s.op == Opcode::RET )
        {
            require( !alphabet.empty() );
            return;
        }

        if ( s.op == Opcode::STORE )
        {
            require( !alphabet.empty() );
            require( p.params( fn ).size() == 1 );
            require( a == functions[ fn ].base );
            require( b < constants );
            require( bytes[ b ] == 4 );
            require( values[ b ] < pointer );
            require( code[ pos ].op == Opcode::RET );
            return;
        }

        if ( s.op == Opcode::COPY )
        {
            require( a >= locals );
            require( b == destination );
            continue;
        }

        require( s.op == Opcode::EQUAL || s.op == Opcode::UNEQUAL );
        require( b == destination );
        require( c < constants );
        require( values[ c ] < pointer );
        require( a >= locals );
        require( a != destination );

        const auto &branch = code[ pos ];
        require( branch.op == Opcode::BRANCH );
        require( branch.arg[ 0 ] == a );

        if ( std::find( alphabet.begin(), alphabet.end(), values[ c ] ) == alphabet.end() )
        {
            require( alphabet.size() < Limits::max_alphabet_size );
            alphabet.push_back( values[ c ] );
        }

        pos = s.op == Opcode::EQUAL ? branch.no : branch.yes;
    }

    throw Decline{};
}

} // namespace sala::sym::finite::detail
