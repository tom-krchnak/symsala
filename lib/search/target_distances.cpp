#include "search/target_distances.hpp"
#include "exec/state.hpp"
#include "utils/iter.hpp"

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>


namespace sala::sym::search
{

template< typename T, typename Comp >
using priority_queue = std::priority_queue< T, std::vector< T >, Comp >;

u64 TargetDistances::instr_id( ProgramLocation loc ) const
{
    const u64 function = loc.func;
    if ( function + 1 >= _function_offsets.size() )
        return infinity;

    const auto first_block = _function_offsets[ function ];
    if ( loc.block >= _function_offsets[ function + 1 ] - first_block )
        return infinity;

    const auto block = first_block + loc.block;
    const auto first_instr = _block_offsets[ block ];
    if ( loc.instr >= _block_offsets[ block + 1 ] - first_instr )
        return infinity;

    return first_instr + loc.instr;
}

TargetDistances::Distance TargetDistances::distance( ProgramLocation loc ) const
{
    const auto id = instr_id( loc );
    return id == infinity ? infinity : _distances[ id ].target;
}

TargetDistances::Distance TargetDistances::return_distance(
    ProgramLocation loc ) const
{
    const auto id = instr_id( loc );
    return id == infinity ? infinity : _distances[ id ].returning;
}

TargetDistances::Distance TargetDistances::stack_distance(
    const exec::State &state ) const
{
    const auto &frames = state.frames;
    if ( frames.empty() )
        return infinity;

    auto best = infinity;
    Distance ret = 0;
    for ( const auto &frame : util::reversed( frames ) )
    {
        auto loc = frame.loc;
        if ( &frame != &frames.back() )
        {
            if ( loc.instr == std::numeric_limits< u32 >::max() )
                return best;
            ++loc.instr;
        }

        best = std::min( best, add( ret, distance( loc ) ) );
        ret = add( ret, return_distance( loc ) );
    }

    if ( is_initializer( frames.front().loc.func ) )
        best = std::min( best, add( ret, entry_distance() ) );

    return best;
}

struct TargetDistances::Builder
{
    Builder( TargetDistances &result, const Program &program, std::string_view target )
        : result( result )
        , program( program )
        , target( target )
    {}

    void build()
    {
        index_program();
        build_edges();
        solve_returns();
        add_call_edges();
        solve_targets();
    }

private:

    struct Edge
    {
        u64 predecessor;
        Distance cost;
    };

    struct Call
    {
        u64 instruction;
        u64 entry;
        u64 next;
    };

    using Item = std::pair< Distance, u64 >;
    using Queue = priority_queue< Item, std::greater< Item > >;

    void index_program()
    {
        result._function_offsets.push_back( 0 );
        result._block_offsets.push_back( 0 );
        u64 count = 0;

        for ( const auto &function : program.functions() )
        {
            for ( const auto &block : function.basic_blocks() )
            {
                count += block.instructions().size();
                result._block_offsets.push_back( count );
            }

            result._function_offsets.push_back( result._block_offsets.size() - 1 );
        }

        result._distances.resize( count );
        incoming.resize( count );
        call_users.resize( count );
    }

    void add_edge( u64 from, u64 to, Distance cost = 1 )
    {
        if ( to != infinity && cost != infinity )
            incoming[ to ].push_back( { from, cost } );
    }

    void build_edges()
    {
        const auto &functions = program.functions();

        for ( u32 f = 0; f < functions.size(); ++f )
        {
            const auto &blocks = functions[ f ].basic_blocks();
            for ( u32 b = 0; b < blocks.size(); ++b )
            {
                for ( u32 i = 0; i < blocks[ b ].instructions().size(); ++i )
                    build_instruction_edges( { f, b, i } );
            }
        }
    }

    void build_instruction_edges( ProgramLocation loc )
    {
        const auto id = result.instr_id( loc );
        const auto next = result.instr_id( { loc.func, loc.block, loc.instr + 1 } );
        const auto &instr = program.instr( loc );

        switch ( instr.opcode() )
        {
            case Opcode::HALT:
                return;
            case Opcode::RET:
            {
                returns.push_back( id );
                return;
            }
            case Opcode::JUMP:
            case Opcode::BRANCH:
            {
                for ( const auto successor : program.block( loc ).successors() )
                    add_edge( id, result.instr_id( { loc.func, successor, 0 } ) );

                return;
            }
            case Opcode::CALL:
            {
                build_call_edges( id, next, instr );
                return;
            }
            default:
            {
                add_edge( id, next );
                return;
            }
        }
    }

    void build_call_edges( u64 id, u64 next, const Instr &instr )
    {
        const auto &functions = program.functions();
        if ( instr.operands().empty() || instr.descriptors().empty()
                || instr.descriptors()[ 0 ] != Descriptor::FUNCTION
                || instr.operands()[ 0 ] >= functions.size() )
        {
            add_edge( id, next );
            return;
        }

        const auto callee_id = instr.operands()[ 0 ];
        const auto &callee = functions[ callee_id ];
        if ( callee.name() == target )
        {
            goals.push_back( id );
            return;
        }
        if ( callee.is_external() )
        {
            add_edge( id, next );
            return;
        }

        const auto entry = result.instr_id( { callee_id, 0, 0 } );
        const auto index = calls.size();
        calls.push_back( { id, entry, next } );

        if ( entry != infinity )
            call_users[ entry ].push_back( index );

        if ( next != infinity )
            call_users[ next ].push_back( index );
    }

    void solve_returns()
    {
        Queue ready;

        auto relax = [ & ]( u64 id, Distance candidate )
        {
            auto &current = result._distances[ id ].returning;
            if ( candidate < current )
            {
                current = candidate;
                ready.emplace( candidate, id );
            }
        };

        for ( const auto id : returns )
            relax( id, 1 );

        while ( !ready.empty() )
        {
            const auto [ distance, id ] = ready.top();
            ready.pop();

            if ( distance != result._distances[ id ].returning )
                continue;

            for ( const auto &edge : incoming[ id ] )
                relax( edge.predecessor, add( edge.cost, distance ) );

            for ( const auto index : call_users[ id ] )
            {
                const auto &call = calls[ index ];
                if ( call.entry != infinity && call.next != infinity )
                {
                    relax( call.instruction, add( 1, add(
                        result._distances[ call.entry ].returning,
                        result._distances[ call.next ].returning ) ) );
                }
            }
        }
    }

    void add_call_edges()
    {
        for ( const auto &call : calls )
        {
            add_edge( call.instruction, call.entry );

            if ( call.entry == infinity )
                continue;

            add_edge( call.instruction, call.next,
                add( 1, result._distances[ call.entry ].returning ) );
        }
    }

    void solve_targets()
    {
        Queue ready;
        auto relax = [ & ]( u64 id, Distance candidate )
        {
            auto &current = result._distances[ id ].target;
            if ( candidate < current )
            {
                current = candidate;
                ready.emplace( candidate, id );
            }
        };

        for ( const auto id : goals )
            relax( id, 0 );

        while ( !ready.empty() )
        {
            const auto [ distance, id ] = ready.top();
            ready.pop();
            if ( distance != result._distances[ id ].target )
                continue;

            for ( const auto &edge : incoming[ id ] )
                relax( edge.predecessor, add( edge.cost, distance ) );
        }
    }

    TargetDistances &result;
    const Program &program;
    std::string_view target;

    std::vector< std::vector< Edge > > incoming;
    std::vector< std::vector< u64 > > call_users;

    std::vector< Call > calls;
    std::vector< u64 > returns;
    std::vector< u64 > goals;
};

TargetDistances::TargetDistances( const Program &program, std::string_view target )
    : _entry( program.entry_index() )
    , _initializer( program.initial_index() )
{
    Builder( *this, program, target ).build();
}

} // namespace sala::sym::search
