#include "exec/exec.hpp"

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

opt< Executor::BranchFold > Executor::find_fold( ProgramLocation loc ) const
{
    const auto &function = _program.function( loc.func );
    const auto &blocks = function.basic_blocks();
    const auto &successors = blocks.at( loc.block ).successors();
    if ( successors.size() != 2 || successors[ 0 ] == successors[ 1 ] )
        return {};

    BranchFold fold{ { successors[ 0 ], successors[ 1 ] }, 0, 0 };
    for ( u32 side = 0; side < 2; ++side )
    {
        const auto index = fold.arms[ side ];
        const bool invalid_arm = index >= blocks.size() || index == loc.block;
        if ( invalid_arm )
            return {};

        const auto &arm = blocks[ index ];
        const bool invalid_shape = arm.instructions().size() != 2
            || arm.successors().size() != 1
            || arm.instructions().back().opcode() != Opcode::JUMP
            || !arm.instructions().back().operands().empty()
            || !arm.instructions().back().descriptors().empty();
        if ( invalid_shape )
            return {};

        const auto join = arm.successors()[ 0 ];
        const bool invalid_join = join >= blocks.size() || join == loc.block
            || join == fold.arms[ 0 ] || join == fold.arms[ 1 ]
            || ( side != 0 && join != fold.join );
        if ( invalid_join )
            return {};

        fold.join = join;

        const auto &instr = arm.instructions()[ 0 ];
        const auto arity = fold_arity( instr.opcode() );
        const bool invalid_instruction = arity == 0
            || instr.operands().size() != arity
            || instr.descriptors().size() != arity
            || instr.descriptors()[ 0 ] != Descriptor::LOCAL
            || instr.operands()[ 0 ] >= function.local_variables().size()
            || instr.modifier() == Modifier::FLOATING
            || instr.modifier() == Modifier::FLOATING_UNORDERED;
        if ( invalid_instruction )
            return {};

        const auto destination = instr.operands()[ 0 ];
        if ( side != 0 && destination != fold.destination )
            return {};

        fold.destination = destination;

        for ( u32 operand = 1; operand < arity; ++operand )
        {
            const auto id = instr.operands()[ operand ];
            switch ( instr.descriptors()[ operand ] )
            {
                case Descriptor::LOCAL:
                    if ( id >= function.local_variables().size() )
                        return {};
                    break;
                case Descriptor::PARAMETER:
                    if ( id >= function.parameters().size() )
                        return {};
                    break;
                case Descriptor::STATIC:
                    if ( id >= _program.statics().size() )
                        return {};
                    break;
                case Descriptor::CONSTANT:
                    if ( id >= _program.constants().size() )
                        return {};
                    break;
                case Descriptor::FUNCTION:
                default:
                    return {};
            }
        }
    }

    return fold;
}

opt< Expr > Executor::fold_value( const State &state, const Instr &instr )
{
    const auto read = [ & ]( u32 operand ) -> opt< Expr >
    {
        const auto id = instr.operands()[ operand ];
        const Expr *address = nullptr;
        switch ( instr.descriptors()[ operand ] )
        {
            case Descriptor::LOCAL:
                address = &state.frame().locals.at( id ); break;
            case Descriptor::PARAMETER:
                address = &state.frame().params.at( id ); break;
            case Descriptor::STATIC:
                address = &state.statics.at( id ); break;
            case Descriptor::CONSTANT:
                address = &state.constants.at( id ); break;
            case Descriptor::FUNCTION:
            default:
                return {};
        }

        const auto func = state.frame().loc.func;
        const auto bytes = _program.operand_size( func, instr, operand );
        if ( bytes == 0 || bytes > std::numeric_limits< u32 >::max() / 8 )
            return {};

        return _memory.probe_load( state, *address, bytes );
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
    const auto fold = find_fold( state.frame().loc );

    const bool unsupported = !fold
        || branch.condition.is_true() || branch.condition.is_false()
        || state.depth > std::numeric_limits< u64 >::max() - 2;
    if ( unsupported )
        return false;

    if ( branch.false_block != fold->arms[ 0 ]
            || branch.true_block != fold->arms[ 1 ] )
        return false;

    const auto left = fold_value( state, _program.block(
        func, fold->arms[ 0 ] ).instructions()[ 0 ] );
    if ( !left )
        return false;

    const auto right = fold_value( state, _program.block(
        func, fold->arms[ 1 ] ).instructions()[ 0 ] );
    if ( !right )
        return false;

    const auto result = ite( branch.condition, *right, *left ).simplify();
    const auto bytes = _program.locals( func )[ fold->destination ].num_bytes();

    auto memory = _memory.probe_store( state, state.frame().locals.at(
        fold->destination ), bytes, result );
    if ( !memory )
        return false;

    const auto feasible = _queries.may_be_true( _ctx.TRUE,
        state.path_cond.constraints() );
    if ( !feasible.has_value() || !feasible.value() )
        return false;

    state.mem = std::move( *memory );
    state.depth += 2;

    if constexpr ( Statistics::enabled )
        _stats.eval.instructions += 2;

    jump( state, fold->join );
    return true;
}

} // namespace sala::sym::exec
