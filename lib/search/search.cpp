#include "search/search.hpp"

#include "core/config.hpp"
#include "core/external_symbol.hpp"
#include "search/astar.hpp"
#include "search/astar2.hpp"
#include "search/bfs.hpp"
#include "search/dfs.hpp"
#include "search/progress_astar.hpp"
#include "search/scouted.hpp"


namespace sala::sym
{
namespace
{

bool scalar_input_call( const Program &program, const Instr &instr )
{
    const bool direct_call = instr.opcode() == Opcode::CALL
        && !instr.descriptors().empty()
        && instr.descriptors().front() == Descriptor::FUNCTION
        && !instr.operands().empty()
        && instr.operands().front() < program.functions().size();
    if ( !direct_call )
        return false;

    const auto &callee = program.function( instr.operands().front() );
    return callee.is_external()
        && describe_external( callee.name() ).input_type.has_value();
}

bool clock_shaped( const Program &program )
{
    const auto &blocks = program.entry().basic_blocks();
    bool has_back_edge = false;
    bool has_input = false;

    for ( u32 b = 0; b < blocks.size(); ++b )
    {
        for ( const auto successor : blocks[ b ].successors() )
        {
            if ( successor <= b )
                has_back_edge = true;
        }

        for ( const auto &instr : blocks[ b ].instructions() )
        {
            if ( instr.opcode() == Opcode::RET )
                return false;

            has_input = has_input || scalar_input_call( program, instr );
        }
    }

    return has_back_edge && has_input;
}

bool competing_fork( const search::AStar &primary, view< exec::State * > successors )
{
    if ( successors.size() != 2 )
        return false;

    for ( const auto *child : successors )
    {
        ASSERT( child != nullptr, "cannot enqueue a null state" );
        if ( primary.distance( *child ) == search::TargetDistances::infinity )
            return false;
    }

    return true;
}

} // namespace

ptr< Searcher > make_searcher( const SearchConfig &config,
    const Program &program, std::string_view target,
    const exec::StateManager &states )
{
    switch ( config.strategy )
    {
        case search::Strategy::DFS:
        {
            return make_ptr< search::DFS >();
        }
        case search::Strategy::BFS:
        {
            return make_ptr< search::BFS >();
        }
        case search::Strategy::AStar2:
        {
            ASSERT( !target.empty(), "A*2 search requires a target" );
            return make_ptr< search::AStar2 >( program, target );
        }
        case search::Strategy::ProgressAStar:
        {
            ASSERT( !target.empty(), "progress A* search requires a target" );
            return make_ptr< search::ProgressAStar<> >( program, target );
        }
        case search::Strategy::AStar:
        {
            ASSERT( !target.empty(), "A* search requires a target" );
            if ( clock_shaped( program ) )
            {
                using ScoutedAStar = search::Scouted< search::AStar, search::DFS >;
                return make_ptr< ScoutedAStar >( states, search::AStar(
                    program, target ), search::DFS{}, competing_fork );
            }

            return make_ptr< search::AStar >( program, target );
        }
    }

    UNREACHABLE();
}

} // namespace sala::sym
