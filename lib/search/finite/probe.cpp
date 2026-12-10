#include "search/finite/machine.hpp"

#include <algorithm>
#include <set>

namespace sala::sym::finite::detail
{

void Machine::search()
{
    enter( p.initial_index() );
    require( run() == End );
    require( code[ pc - 1 ].op == Opcode::RET );

    enter( p.entry_index() );
    if ( !p.entry().parameters().empty() )
        values[ functions[ fn ].base ] = pointer + ret;

    require( run() == Boundary );
    discover_domain();
    result.recognized = true;

    std::set< Key > seen;
    auto remember = [ & ]()
    {
        return seen.emplace( values.begin() + constants,
            values.begin() + boundary_end );
    };

    struct Node
    {
        const Key *key;
        u32 parent, input, depth;
    };

    std::vector< Node > nodes{ { &*remember().first, absent, 0, 0 } };
    result.states = 1;
    const auto estimated_state_bytes = Limits::state_overhead_bytes
        + ( boundary_end - constants ) * sizeof( u64 );
    const auto max_states = std::min< size_t >( Limits::max_states,
        Limits::frontier_memory_bytes / estimated_state_bytes );

    for ( u32 i = 0; i < nodes.size(); ++i )
    {
        const auto node = nodes[ i ];
        if ( node.depth >= max_input_depth )
            break;

        for ( u32 input : alphabet )
        {
            require( result.transitions < Limits::max_transitions );
            require( Clock::now() < deadline );

            ++result.transitions;
            std::copy( node.key->begin(), node.key->end(), values.begin() + constants );
            callers.clear();
            fn = p.entry_index();
            pc = site + 1;
            values[ destination ] = input;

            switch ( run() )
            {
                case Target:
                {
                    ConcreteTestCase test;
                    const auto width = input_info( type, p.num_cpu_bits() ).width;
                    test.inputs.push_back( { type, width, input } );
                    for ( auto j = i; nodes[ j ].parent != absent; j = nodes[ j ].parent )
                        test.inputs.push_back( { type, width, nodes[ j ].input } );

                    std::reverse( test.inputs.begin(), test.inputs.end() );
                    result.candidate = std::move( test );
                    return;
                }
                case Boundary:
                    if ( const auto [ key, fresh ] = remember(); fresh )
                    {
                        require( nodes.size() < max_states );
                        nodes.push_back( { &*key, i, input, node.depth + 1 } );
                        ++result.states;
                    }
                    break;
                case End:
                    break;
            }
        }
    }
}

} // namespace sala::sym::finite::detail

namespace sala::sym::finite
{
ProbeResult probe( const Program &p, const std::string &target )
{
    ProbeResult result;
    try
    {
        detail::Machine( p, target, result ).search();
    }
    catch ( const detail::Decline & )
    {
    }
    catch ( const std::bad_alloc & )
    {
    }
    return result;
}
} // namespace sala::sym::finite
