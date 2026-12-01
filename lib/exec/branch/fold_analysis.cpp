#include "exec/branch/fold_analysis.hpp"

#include <algorithm>


namespace sala::sym::exec
{
namespace
{

bool fold_block( const sala::BasicBlock &block )
{
    const auto &instructions = block.instructions();
    const bool valid = block.successors().size() == 1
        && instructions.size() >= 2 && instructions.size() <= 9
        && instructions.back().opcode() == Opcode::JUMP
        && instructions.back().operands().empty()
        && instructions.back().descriptors().empty();

    return valid;
}

u32 fold_arity( Opcode opcode )
{
    switch ( opcode )
    {
        case Opcode::COPY:
        case Opcode::EXTEND:
        case Opcode::TRUNCATE:
        case Opcode::P2I:
        case Opcode::I2P:
            return 2;
        case Opcode::AND:
        case Opcode::OR:
        case Opcode::XOR:
        case Opcode::SHL:
        case Opcode::SHR:
            return 3;
        default:
            return 0;
    }
}

} // namespace

opt< BranchFoldAnalysis::Shape > BranchFoldAnalysis::find( ProgramLocation loc )
{
    auto &function = _folds.at( loc.func );
    if ( function.empty() )
        function.resize( _program.function( loc.func ).basic_blocks().size() );

    auto &cached = function.at( loc.block );
    if ( !cached.analyzed )
    {
        const auto shape = recognize( loc );
        cached.rejected = !shape;
        if ( shape )
            cached.shape = *shape;

        cached.analyzed = true;
    }

    if ( cached.rejected )
        return {};

    return cached.shape;
}

bool BranchFoldAnalysis::indirect_read( const Instr &instr ) const
{
    const auto opcode = instr.opcode();
    if ( opcode == Opcode::LOAD || opcode == Opcode::MEMCPY
            || opcode == Opcode::MEMMOVE )
        return true;

    if ( opcode != Opcode::CALL )
        return false;

    const bool invalid_call = instr.operands().empty()
        || instr.descriptors().empty()
        || instr.descriptors()[ 0 ] != Descriptor::FUNCTION
        || instr.operands()[ 0 ] >= _program.functions().size();
    if ( invalid_call )
        return true;

    const auto callee = instr.operands()[ 0 ];
    const auto &function = _program.function( callee );
    if ( !function.is_external() )
        return _indirect_functions[ callee ];

    const auto &name = function.name();
    const bool scalar_input = name.starts_with( "__VERIFIER_nondet_" )
        && name != "__VERIFIER_nondet_memory";

    return !scalar_input && name != "abort"
        && name != "__assert_fail" && name != "exit";
}

bool BranchFoldAnalysis::block_reads_indirectly( const sala::BasicBlock &block ) const
{
    return std::any_of( block.instructions().begin(), block.instructions().end(),
        [ & ]( const Instr &instr ) { return indirect_read( instr ); } );
}

void BranchFoldAnalysis::analyze_indirect_functions()
{
    _indirect_functions.resize( _program.functions().size() );
    bool changed;
    do
    {
        changed = false;
        for ( u32 f = 0; f < _program.functions().size(); ++f )
        {
            if ( _indirect_functions[ f ] )
                continue;

            for ( const auto &block : _program.function( f ).basic_blocks() )
            {
                if ( block_reads_indirectly( block ) )
                {
                    _indirect_functions[ f ] = true;
                    changed = true;
                    break;
                }
            }
        }
    } while ( changed );
}

void BranchFoldAnalysis::analyze_observers( u32 function )
{
    const auto &blocks = _program.function( function ).basic_blocks();
    auto &observable = _observers[ function ];
    observable.resize( blocks.size() );

    std::vector< std::vector< u32 > > predecessors( blocks.size() );
    std::vector< u32 > pending;

    for ( u32 index = 0; index < blocks.size(); ++index )
    {
        const auto &block = blocks[ index ];
        for ( const auto successor : block.successors() )
        {
            if ( successor < blocks.size() )
                predecessors[ successor ].push_back( index );
        }

        observable[ index ] = block_reads_indirectly( block );
        if ( observable[ index ] )
            pending.push_back( index );
    }

    for ( std::size_t i = 0; i < pending.size(); ++i )
    {
        for ( const auto predecessor : predecessors[ pending[ i ] ] )
        {
            if ( !observable[ predecessor ] )
            {
                observable[ predecessor ] = true;
                pending.push_back( predecessor );
            }
        }
    }
}

bool BranchFoldAnalysis::observable_from( u32 function, u32 block )
{
    if ( _indirect_functions.empty() )
        analyze_indirect_functions();
    if ( _observers[ function ].empty() )
        analyze_observers( function );

    return _observers[ function ][ block ];
}

opt< BranchFoldAnalysis::Shape >
BranchFoldAnalysis::recognize_shape( ProgramLocation loc ) const
{
    const auto &blocks = _program.function( loc.func ).basic_blocks();
    const auto &successors = blocks.at( loc.block ).successors();
    if ( successors.size() != 2 || successors[ 0 ] == successors[ 1 ] )
        return {};

    Shape fold{ { successors[ 0 ], successors[ 1 ] }, {}, 0, 0, 0 };
    for ( u32 side = 0; side < 2; ++side )
    {
        const auto arm = fold.arms[ side ];
        if ( arm >= blocks.size() || arm == loc.block
                || !fold_block( blocks[ arm ] ) )
            return {};

        fold.edges[ side ] = blocks[ arm ].successors()[ 0 ];
        if ( fold.edges[ side ] >= blocks.size() )
            return {};
    }

    const bool edge_copies = fold.edges[ 0 ] != fold.edges[ 1 ];
    if ( edge_copies )
    {
        for ( const auto edge : fold.edges )
        {
            const bool invalid_edge = edge == loc.block || edge == fold.arms[ 0 ]
                || edge == fold.arms[ 1 ] || !fold_block( blocks[ edge ] );
            if ( invalid_edge )
                return {};
        }

        const bool different_joins = blocks[ fold.edges[ 0 ] ].successors()[ 0 ]
            != blocks[ fold.edges[ 1 ] ].successors()[ 0 ];
        if ( different_joins )
            return {};

        fold.join = blocks[ fold.edges[ 0 ] ].successors()[ 0 ];
    }
    else
        fold.join = fold.edges[ 0 ];

    const bool invalid_join = fold.join >= blocks.size()
        || fold.join == loc.block || fold.join == fold.arms[ 0 ]
        || fold.join == fold.arms[ 1 ] || ( edge_copies && (
            fold.join == fold.edges[ 0 ] || fold.join == fold.edges[ 1 ] ) );
    if ( invalid_join )
        return {};

    return fold;
}

bool BranchFoldAnalysis::valid_instruction( u32 function, const Instr &instr ) const
{
    const auto &f = _program.function( function );
    const auto local_count = f.local_variables().size();
    const auto arity = fold_arity( instr.opcode() );

    const bool invalid = arity == 0 || instr.operands().size() != arity
        || instr.descriptors().size() != arity
        || instr.descriptors()[ 0 ] != Descriptor::LOCAL
        || instr.operands()[ 0 ] >= local_count
        || instr.modifier() == Modifier::FLOATING
        || instr.modifier() == Modifier::FLOATING_UNORDERED;
    if ( invalid )
        return false;

    for ( u32 operand = 1; operand < arity; ++operand )
    {
        const auto id = instr.operands()[ operand ];
        switch ( instr.descriptors()[ operand ] )
        {
            case Descriptor::LOCAL:
                if ( id >= local_count )
                    return false;
                break;
            case Descriptor::PARAMETER:
                if ( id >= f.parameters().size() )
                    return false;
                break;
            case Descriptor::STATIC:
                if ( id >= _program.statics().size() )
                    return false;
                break;
            case Descriptor::CONSTANT:
                if ( id >= _program.constants().size() )
                    return false;
                break;
            default:
                return false;
        }
    }
    return true;
}

bool BranchFoldAnalysis::inspect_block( u32 function,
    u32 block, ArmFacts &facts ) const
{
    const auto &instructions = _program.block( function, block ).instructions();
    facts.cost += instructions.size();

    for ( std::size_t i = 0; i + 1 < instructions.size(); ++i )
    {
        const auto &instr = instructions[ i ];
        if ( !valid_instruction( function, instr ) )
            return false;

        facts.destinations.push_back( instr.operands()[ 0 ] );
        for ( u32 operand = 0; operand < instr.operands().size(); ++operand )
        {
            if ( instr.descriptors()[ operand ] == Descriptor::LOCAL )
                facts.mentions.push_back( instr.operands()[ operand ] );
        }
    }

    return true;
}

bool BranchFoldAnalysis::count_local_mentions( u32 function )
{
    auto &counts = _mentions[ function ];
    if ( !counts.empty() )
        return true;

    counts.resize( _program.locals( function ).size() );
    for ( const auto &block : _program.function( function ).basic_blocks() )
    {
        for ( const auto &instr : block.instructions() )
        {
            if ( instr.descriptors().size() != instr.operands().size() )
            {
                counts.clear();
                return false;
            }

            for ( u32 i = 0; i < instr.operands().size(); ++i )
            {
                const bool local = instr.descriptors()[ i ] == Descriptor::LOCAL
                    && instr.operands()[ i ] < counts.size();
                if ( local )
                    ++counts[ instr.operands()[ i ] ];
            }
        }
    }

    return true;
}

bool BranchFoldAnalysis::reads_incoming( u32 function, u32 block,
    u32 local, bool &defined ) const
{
    const auto &instructions = _program.block( function, block ).instructions();
    for ( std::size_t i = 0; i + 1 < instructions.size(); ++i )
    {
        const auto &instr = instructions[ i ];
        for ( u32 op = 1; !defined && op < instr.operands().size(); ++op )
        {
            const auto desc = instr.descriptors()[ op ];
            const bool reads_local = desc == Descriptor::LOCAL
                && instr.operands()[ op ] == local;
            if ( reads_local )
                return true;
        }

        if ( instr.operands()[ 0 ] == local )
            defined = true;
    }

    return false;
}

bool BranchFoldAnalysis::private_temporaries( u32 function, const Shape &fold,
    const std::array< ArmFacts, 2 > &facts )
{
    if ( !count_local_mentions( function ) )
        return false;

    const auto &counts = _mentions[ function ];
    for ( u32 side = 0; side < 2; ++side )
    {
        const auto &arm = facts[ side ];
        const auto &other = facts[ 1 - side ].destinations;

        for ( std::size_t i = 0; i + 1 < arm.destinations.size(); ++i )
        {
            const auto local = arm.destinations[ i ];

            const bool visible = local == fold.destination
                || std::find( other.begin(), other.end(), local ) != other.end()
                || std::count( arm.mentions.begin(), arm.mentions.end(), local ) != counts[ local ];
            if ( visible )
                return false;

            bool defined = false;
            const bool loop_carried = reads_incoming( function, fold.arms[ side ], local, defined )
                || ( fold.edges[ side ] != fold.join
                    && reads_incoming( function, fold.edges[ side ], local, defined ) );
            if ( loop_carried )
                return false;
        }
    }
    return true;
}

opt< BranchFoldAnalysis::Shape > BranchFoldAnalysis::recognize( ProgramLocation loc )
{
    auto fold = recognize_shape( loc );
    if ( !fold )
        return {};

    std::array< ArmFacts, 2 > facts;
    for ( u32 side = 0; side < 2; ++side )
    {
        const bool invalid = !inspect_block( loc.func, fold->arms[ side ], facts[ side ] )
            || ( fold->edges[ side ] != fold->join
                && !inspect_block( loc.func, fold->edges[ side ], facts[ side ] ) );
        if ( invalid )
            return {};
    }

    fold->destination = facts[ 0 ].destinations.back();

    const bool incompatible = fold->destination != facts[ 1 ].destinations.back()
        || facts[ 0 ].cost != facts[ 1 ].cost;
    if ( incompatible )
        return {};

    fold->cost = facts[ 0 ].cost;

    const bool skipped_stores = facts[ 0 ].destinations.size() > 1
        || facts[ 1 ].destinations.size() > 1;
    if ( !skipped_stores )
        return fold;

    if ( !private_temporaries( loc.func, *fold, facts )
            || observable_from( loc.func, fold->join ) )
        return {};

    return fold;
}

} // namespace sala::sym::exec
