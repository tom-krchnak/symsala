#include "exec/branch/folder.hpp"
#include "exec/branch/fold_checks.hpp"
#include "exec/eval/pure.hpp"
#include "expr/context.hpp"

#include <algorithm>
#include <limits>


namespace sala::sym::exec
{

opt< Expr > BranchFolder::fold_value( const State &state, const Instr &instr,
    view< Temporary > temporaries, std::vector< FoldInput > &inputs )
{
    const auto read = [ & ]( u32 operand ) -> opt< Expr >
    {
        const auto id = instr.operands()[ operand ];
        const auto descriptor = instr.descriptors()[ operand ];
        if ( descriptor == Descriptor::LOCAL )
        {
            for ( const auto &temporary : temporaries )
                if ( temporary.local == id )
                    return temporary.value;
        }
        for ( const auto &input : inputs )
            if ( input.descriptor == descriptor && input.index == id )
                return input.value;

        const Expr *address = nullptr;
        switch ( descriptor )
        {
            case Descriptor::LOCAL:
                address = &state.frame().local_address( id ); break;
            case Descriptor::PARAMETER:
                address = &state.frame().parameter_address( id ); break;
            case Descriptor::STATIC:
                address = &state.globals().statics.at( id ); break;
            case Descriptor::CONSTANT:
                address = &state.globals().constants.at( id ); break;
            case Descriptor::FUNCTION:
            default:
                return {};
        }

        const auto func = state.frame().loc.func;
        const auto bytes = _program.operand_size( func, instr, operand );
        if ( bytes == 0 || bytes > std::numeric_limits< u32 >::max() / 8 )
            return {};

        const auto value = _memory.probe_load( state, *address, bytes );
        if ( value )
            inputs.push_back( { descriptor, id, *value } );
        return value;
    };

    const auto source = read( 1 );
    if ( !source )
        return {};

    const auto bytes = _program.operand_size( state.frame().loc.func, instr, 0 );
    if ( bytes == 0 || bytes > std::numeric_limits< u32 >::max() / 8 )
        return {};

    const u32 target = bytes * 8;
    const auto width = source->width();
    const auto opcode = instr.opcode();

    if ( fold::value_arity( opcode ) == 3 )
    {
        const auto rhs = read( 2 );
        const bool invalid_widths = !rhs || width != target
            || rhs->width() != target;
        if ( invalid_widths )
            return {};

        return eval::integer_binary( opcode,
            instr.modifier() == Modifier::SIGNED, *source, *rhs );
    }

    const bool invalid_resize = ( opcode == Opcode::COPY && target != width )
        || ( opcode == Opcode::EXTEND && target <= width )
        || ( opcode == Opcode::TRUNCATE && target >= width );
    if ( invalid_resize )
        return {};

    const bool sign_extend = opcode == Opcode::EXTEND
        && instr.modifier() == Modifier::SIGNED;
    return eval::resize( *source, target, sign_extend );
}

opt< PreparedFold > BranchFolder::prepare_diamond(
    const State &state, const eval::Branch &branch )
{
    const auto func = state.frame().loc.func;
    const auto fold = _branch_folds.find( state.frame().loc );

    const bool unsupported = !fold
        || branch.condition.is_true() || branch.condition.is_false()
        || state.depth > std::numeric_limits< u64 >::max() - fold->cost;
    if ( unsupported )
        return {};

    const bool mismatched_arms = branch.false_block != fold->arms[ 0 ]
        || branch.true_block != fold->arms[ 1 ];
    if ( mismatched_arms )
        return {};

    std::vector< FoldInput > inputs;
    std::array< opt< Expr >, 2 > values;
    for ( u32 side = 0; side < 2; ++side )
    {
        std::vector< Temporary > temp;
        const auto evaluate = [ & ]( u32 block ) -> bool
        {
            const auto &instructions = _program.block( func, block ).instructions();
            for ( std::size_t i = 0; i + 1 < instructions.size(); ++i )
            {
                const auto &instr = instructions[ i ];
                const auto value = fold_value( state, instr, temp, inputs );
                if ( !value )
                    return false;

                const auto dest = instr.operands()[ 0 ];
                const auto bytes = _program.locals( func )[ dest ].num_bytes();

                const auto &local = state.frame().local_address( dest );
                if ( !_memory.probe_store( state, local, bytes, *value ) )
                    return false;

                auto previous = std::find_if( temp.begin(), temp.end(),
                    [ & ]( const auto &entry ) { return entry.local == dest; } );

                if ( previous == temp.end() )
                    temp.push_back( Temporary{ dest, *value } );
                else
                    previous->value = *value;

                values[ side ] = *value;
            }

            return true;
        };

        const bool failed = !evaluate( fold->arms[ side ] )
            || ( fold->edges[ side ] != fold->join
                && !evaluate( fold->edges[ side ] ) );
        if ( failed )
            return {};
    }

    const auto result = ite( branch.condition,
        *values[ 1 ], *values[ 0 ] ).simplify();
    const auto bytes = _program.locals( func )[ fold->destination ].num_bytes();

    const auto &local = state.frame().local_address( fold->destination );
    auto memory = _memory.probe_store( state, local, bytes, result );
    if ( !memory )
        return {};

    return PreparedFold{ std::move( *memory ), fold->cost, fold->join };
}

} // namespace sala::sym::exec
