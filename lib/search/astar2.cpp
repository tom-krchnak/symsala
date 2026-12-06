#include "search/astar2.hpp"

#include <cmath>
#include <limits>


namespace sala::sym::search
{

AStar2::AStar2( const Program &program, std::string_view target )
    : _distances( program, target )
    , _observable( _distances.instruction_count() )
{
    const auto mark = [ & ]( ProgramLocation loc )
    {
        const auto id = _distances.instr_id( loc );
        if ( id != TargetDistances::infinity )
            _observable[ id ] = true;
    };

    for ( u32 f = 0; f < program.functions().size(); ++f )
    {
        mark( { f, 0, 0 } );
        const auto &blocks = program.function( f ).basic_blocks();
        for ( u32 b = 0; b < blocks.size(); ++b )
        {
            for ( const auto successor : blocks[ b ].successors() )
                mark( { f, successor, 0 } );

            const auto &instructions = blocks[ b ].instructions();
            for ( u32 i = 1; i < instructions.size(); ++i )
            {
                if ( instructions[ i - 1 ].opcode() == Opcode::CALL )
                    mark( { f, b, i } );
            }
        }
    }
}

u64 AStar2::observation( const exec::State &state ) const
{
    const bool no_arrival = state.frames.empty() || state.external.has_value();
    if ( no_arrival )
        return TargetDistances::infinity;

    const auto id = _distances.instr_id( state.frame().loc );
    const bool observed = id != TargetDistances::infinity && _observable[ id ];
    return observed ? id : TargetDistances::infinity;
}

double AStar2::next_penalty( u64 observation ) const
{
    if ( observation == TargetDistances::infinity )
        return _active_penalty;

    const auto found = _active->find( observation );
    if ( found == _active->end() )
        return 0;

    const auto visits = found->second.count + 1;
    constexpr u64 threshold = 3;
    if ( visits <= threshold )
        return 0;

    return found->second.first_rank
        * std::log10( static_cast< double >( visits - threshold + 1 ) );
}

void AStar2::publish( exec::State &state )
{
    ASSERT( _active != nullptr, "A*2 search has not started" );
    ASSERT( _ticket != TargetDistances::infinity, "search ticket IDs exhausted" );

    const auto id = observation( state );
    const auto penalty = next_penalty( id );
    const auto h = _distances.stack_distance( state );
    const double score = h == TargetDistances::infinity
        ? std::numeric_limits< double >::infinity()
        : static_cast< double >( h ) + penalty;

    _pending.push( { &state, score, _ticket++, _active, id, penalty } );
}

void AStar2::start( exec::State &initial )
{
    _pending = {};
    _ticket = 0;
    _active = make_ref< Counts >();
    _active_penalty = 0;
    publish( initial );
}

exec::State &AStar2::take()
{
    ASSERT( !empty(), "no state to take" );
    auto entry = _pending.top();
    _pending.pop();
    _active = std::move( entry.prefix );
    _active_penalty = entry.penalty;

    if ( entry.observation != TargetDistances::infinity )
    {
        if ( _active.use_count() > 1 )
            _active = make_ref< Counts >( *_active );

        const auto first_rank = static_cast< u64 >( _active->size() ) + 1;
        auto visit = _active->try_emplace( entry.observation,
            Visit{ first_rank, 0 } ).first;

        ++visit->second.count;
    }

    return *entry.state;
}

void AStar2::update( const exec::State &, view< exec::State * > successors )
{
    for ( auto *state : successors )
    {
        ASSERT( state != nullptr, "cannot enqueue a null state" );
        publish( *state );
    }
}

} // namespace sala::sym::search
