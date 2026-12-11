#include "exec/exec.hpp"

#include <algorithm>
#include <limits>


namespace sala::sym::exec
{
namespace
{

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

opt< Expr > Executor::fold_value( const State &state, const Instr &instr,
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

    if ( fold_arity( opcode ) == 3 )
    {
        const auto rhs = read( 2 );
        const bool invalid_widths = !rhs || width != target
            || rhs->width() != target;
        if ( invalid_widths )
            return {};

        switch ( opcode )
        {
            case Opcode::AND: return *source & *rhs;
            case Opcode::OR:  return *source | *rhs;
            case Opcode::XOR: return *source ^ *rhs;
            case Opcode::SHL: return shl( *source, *rhs );
            case Opcode::SHR:
            {
                return instr.modifier() == Modifier::SIGNED
                    ? ashr( *source, *rhs ) : lshr( *source, *rhs );
            }
            default: UNREACHABLE();
        }
    }

    const bool invalid_resize = ( opcode == Opcode::COPY && target != width )
        || ( opcode == Opcode::EXTEND && target <= width )
        || ( opcode == Opcode::TRUNCATE && target >= width );
    if ( invalid_resize )
        return {};

    if ( target < width )
        return source->extract( target - 1, 0 );

    if ( target > width )
    {
        const bool sign = opcode == Opcode::EXTEND
            && instr.modifier() == Modifier::SIGNED;
        return sign
            ? sext( *source, target - width )
            : zext( *source, target - width );
    }

    return *source;
}

bool Executor::commit_fold( State &state, mem::State memory, u64 cost, u32 join )
{
    const auto feasible = _queries.may_be_true_on_path( _ctx.TRUE, state.path_cond );
    if ( !feasible.has_value() || !feasible.value() )
        return false;

    state.mem = std::move( memory );
    state.depth += cost;

    if constexpr ( Statistics::enabled )
        _stats.eval.instructions += cost;

    jump( state, join );
    return true;
}

bool Executor::fold_branch( State &state, const eval::Branch &branch )
{
    bool folded = false;
    try
    {
        folded = fold_diamond( state, branch );
    }
    catch ( const exc::Unsupported & ) {}
    catch ( const smt::Unsupported & ) {}
    catch ( const smt::BackendFailure & ) {}

    if ( !folded )
        return false;

    State *successors[] = { &state };
    update_search( state, successors );

    return true;
}

bool Executor::fold_diamond( State &state, const eval::Branch &branch )
{
    const auto func = state.frame().loc.func;
    const auto fold = _branch_folds.find( state.frame().loc );

    const bool unsupported = !fold
        || branch.condition.is_true() || branch.condition.is_false()
        || state.depth > std::numeric_limits< u64 >::max() - fold->cost;
    if ( unsupported )
        return false;

    const bool mismatched_arms = branch.false_block != fold->arms[ 0 ]
        || branch.true_block != fold->arms[ 1 ];
    if ( mismatched_arms )
        return false;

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
            return false;
    }

    const auto result = ite( branch.condition,
        *values[ 1 ], *values[ 0 ] ).simplify();
    const auto bytes = _program.locals( func )[ fold->destination ].num_bytes();

    const auto &local = state.frame().local_address( fold->destination );
    auto memory = _memory.probe_store( state, local, bytes, result );
    if ( !memory )
        return false;

    return commit_fold( state, std::move( *memory ), fold->cost, fold->join );
}

} // namespace sala::sym::exec
