#include "exec/instr/eval.hpp"

#include <limits>

namespace sala::sym::exec::instr
{

u64 Evaluator::operand_size( const State &state, const Instr &instr, u64 operand ) const
{
    const auto index = instr.operands().at( operand );
    const auto &function = _program.functions()[ state.frame().function ];

    switch ( instr.descriptors().at( operand ) )
    {
        case Descriptor::LOCAL:
            return function.local_variables().at( index ).num_bytes();
        case Descriptor::PARAMETER:
            return function.parameters().at( index ).num_bytes();
        case Descriptor::STATIC:
            return _program.static_variables().at( index ).num_bytes();
        case Descriptor::CONSTANT:
            return _program.constants().at( index ).num_bytes();
        case Descriptor::FUNCTION:
            throw UNSUPPORTED( "function operand has no byte size" );
    }

    UNREACHABLE();
}

Expr Evaluator::operand_address( const State &state, const Instr &instr, u64 operand ) const
{
    const auto index = instr.operands().at( operand );

    switch ( instr.descriptors().at( operand ) )
    {
        case Descriptor::LOCAL:
            return state.frame().locals.at( index );
        case Descriptor::PARAMETER:
            return state.frame().params.at( index );
        case Descriptor::STATIC:
            return state.statics.at( index );
        case Descriptor::CONSTANT:
            return state.constants.at( index );
        case Descriptor::FUNCTION:
            throw UNSUPPORTED( "function operand has no memory address" );
    }

    UNREACHABLE();
}

Expr Evaluator::read_operand( State &state, const Instr &instr, u64 operand )
{
    auto address = operand_address( state, instr, operand );
    auto size    = operand_size( state, instr, operand );

    return _memory.load( state, address, size );
}

void Evaluator::write_operand( State &state, const Instr &instr, u64 operand, const Expr &value )
{
    const auto descriptor = instr.descriptors().at( operand );
    if ( descriptor == Descriptor::CONSTANT || descriptor == Descriptor::FUNCTION )
        throw ERROR( "instruction destination is not writable" );

    auto address = operand_address( state, instr, operand );
    auto size    = operand_size( state, instr, operand );

    _memory.store( state, address, size, value );
}

Result Evaluator::binary( State &state, const Instr &instr, Expr::Op op )
{
    const auto modifier = instr.modifier();
    if ( modifier == Modifier::FLOATING || modifier == Modifier::FLOATING_UNORDERED )
        throw UNSUPPORTED( "floating-point arithmetic" );

    const auto lhs = read_operand( state, instr, 1 );
    const auto rhs = read_operand( state, instr, 2 );
    ASSERT( lhs.is_bv() && rhs.is_bv() && lhs.width() == rhs.width(),
        "binary operands must be bitvectors of equal width" );

    write_operand( state, instr, 0, _ctx.make( op, lhs, rhs ).simplify() );
    return Advance{};
}

Result Evaluator::divide( State &state, const Instr &instr, Expr::Op op )
{
    const auto modifier = instr.modifier();
    if ( modifier == Modifier::FLOATING || modifier == Modifier::FLOATING_UNORDERED )
        throw UNSUPPORTED( "floating-point division" );

    const auto lhs = read_operand( state, instr, 1 );
    const auto rhs = read_operand( state, instr, 2 );
    ASSERT( lhs.is_bv() && rhs.is_bv() && lhs.width() == rhs.width(),
        "division operands must be bitvectors of equal width" );

    const auto zero = _ctx.bv_val( 0, rhs.width() );
    if ( !_ctx.make( Expr::Op::Eq, rhs, zero ).simplify().is_false() )
        throw UNSUPPORTED( "division with a possibly zero divisor" );

    if ( op == Expr::Op::SDiv || op == Expr::Op::SRem )
    {
        const auto ones = _ctx.make( Expr::Op::BVNot, zero );
        const auto shift = _ctx.bv_val( lhs.width() - 1, lhs.width() );
        const auto minimum = _ctx.make( Expr::Op::Shl,
            _ctx.bv_val( 1, lhs.width() ), shift );

        const auto overflow = _ctx.make( Expr::Op::And,
            _ctx.make( Expr::Op::Eq, lhs, minimum ),
            _ctx.make( Expr::Op::Eq, rhs, ones ) ).simplify();

        if ( !overflow.is_false() )
            throw UNSUPPORTED( "signed division with possible overflow" );
    }

    write_operand( state, instr, 0, _ctx.make( op, lhs, rhs ).simplify() );
    return Advance{};
}

Result Evaluator::copy( State &state, const Instr &instr, OverlapPolicy overlap )
{
    const auto dst = read_operand( state, instr, 0 );
    const auto src = read_operand( state, instr, 1 );
    const auto extent = read_operand( state, instr, 2 );

    _memory.copy( state, dst, src, extent, overlap );
    return Advance{};
}

Result Evaluator::compare( State &state, const Instr &instr, Expr::Op op )
{
    const auto modifier = instr.modifier();
    if ( modifier == Modifier::FLOATING || modifier == Modifier::FLOATING_UNORDERED )
        throw UNSUPPORTED( "floating-point comparison" );

    const auto lhs = read_operand( state, instr, 1 );
    const auto rhs = read_operand( state, instr, 2 );
    ASSERT( lhs.is_bv() && rhs.is_bv() && lhs.width() == rhs.width(),
        "comparison operands must be bitvectors of equal width" );
    ASSERT( operand_size( state, instr, 0 ) == 1, "comparison result must be one byte" );

    const auto condition = _ctx.make( op, lhs, rhs );
    const auto value = _ctx.make( Expr::Op::Ite, condition,
        _ctx.bv_val( 1, 8 ), _ctx.bv_val( 0, 8 ) );

    write_operand( state, instr, 0, value.simplify() );
    return Advance{};
}

Result Evaluator::convert( State &state, const Instr &instr, Opcode opcode )
{
    const auto modifier = instr.modifier();
    if ( modifier == Modifier::FLOATING || modifier == Modifier::FLOATING_UNORDERED )
        throw UNSUPPORTED( "floating-point conversion" );

    const auto value = read_operand( state, instr, 1 );
    const auto bytes = operand_size( state, instr, 0 );
    ASSERT( bytes > 0 && bytes <= std::numeric_limits< u32 >::max() / 8,
        "conversion destination width is invalid" );

    const u64 target = bytes * 8;
    const auto source = value.width();
    if ( opcode == Opcode::EXTEND )
        ASSERT( target > source, "EXTEND must increase the width" );

    if ( opcode == Opcode::TRUNCATE )
        ASSERT( target < source, "TRUNCATE must decrease the width" );

    Expr converted = value;
    if ( target < source )
        converted = _ctx.make( Expr::Op::Extract, value, target - 1, 0 );
    else if ( target > source )
    {
        const bool sign_extend = opcode == Opcode::EXTEND && modifier == Modifier::SIGNED;
        const auto op = sign_extend ? Expr::Op::SExt : Expr::Op::ZExt;
        converted = _ctx.make( op, value, target - source );
    }

    write_operand( state, instr, 0, converted.simplify() );
    return Advance{};
}

Result Evaluator::step( State &state )
{
    if ( state.frames.empty() )
        throw ERROR( "instruction evaluation requires a frame" );

    const auto &frame = state.frame();

    const auto &function = _program.functions().at( frame.function );
    const auto &block = function.basic_blocks().at( frame.block );
    const auto &instr = block.instructions().at( frame.instruction );

    const bool is_signed = instr.modifier() == Modifier::SIGNED;

    switch ( instr.opcode() )
    {
        case Opcode::NOP:  return Advance{};
        case Opcode::HALT: return Halt{};
        case Opcode::RET:  return Return{};

        case Opcode::ADDRESS:
        {
            write_operand( state, instr, 0, operand_address( state, instr, 1 ) );
            return Advance{};
        }

        case Opcode::COPY:
        {
            write_operand( state, instr, 0, read_operand( state, instr, 1 ) );
            return Advance{};
        }

        case Opcode::LOAD:
        {
            const auto address = read_operand( state, instr, 1 );
            const auto size = operand_size( state, instr, 0 );
            const auto value = _memory.load( state, address, size );

            write_operand( state, instr, 0, value );
            return Advance{};
        }

        case Opcode::STORE:
        {
            const auto address = read_operand( state, instr, 0 );
            const auto size = operand_size( state, instr, 1 );
            const auto value = read_operand( state, instr, 1 );

            _memory.store( state, address, size, value );
            return Advance{};
        }

        case Opcode::MEMCPY:
        {
            return copy( state, instr, OverlapPolicy::Disallow );
        }
        case Opcode::MEMMOVE:
        {
            return copy( state, instr, OverlapPolicy::Allow );
        }

        case Opcode::MEMSET:
        {
            const auto dst = read_operand( state, instr, 0 );
            const auto value = read_operand( state, instr, 1 );
            const auto extent = read_operand( state, instr, 2 );

            _memory.fill( state, dst, value, extent );
            return Advance{};
        }

        case Opcode::FREE:
        {
            const auto address = read_operand( state, instr, 0 );
            _memory.deallocate( state, address );
            return Advance{};
        }

        case Opcode::ADD:
        {
            return binary( state, instr, Expr::Op::Add );
        }
        case Opcode::SUB:
        {
            return binary( state, instr, Expr::Op::Sub );
        }
        case Opcode::MUL:
        {
            return binary( state, instr, Expr::Op::Mul );
        }
        case Opcode::DIV:
        {
            const auto op = is_signed ? Expr::Op::SDiv : Expr::Op::UDiv;
            return divide( state, instr, op );
        }
        case Opcode::REM:
        {
            const auto op = is_signed ? Expr::Op::SRem : Expr::Op::URem;
            return divide( state, instr, op );
        }
        case Opcode::AND:
        {
            return binary( state, instr, Expr::Op::BVAnd );
        }
        case Opcode::OR:
        {
            return binary( state, instr, Expr::Op::BVOr );
        }
        case Opcode::XOR:
        {
            return binary( state, instr, Expr::Op::BVXor );
        }
        case Opcode::SHL:
        {
            return binary( state, instr, Expr::Op::Shl );
        }
        case Opcode::SHR:
        {
            const auto op = is_signed ? Expr::Op::AShr : Expr::Op::LShr;
            return binary( state, instr, op );
        }

        case Opcode::EQUAL:
        {
            return compare( state, instr, Expr::Op::Eq );
        }
        case Opcode::UNEQUAL:
        {
            return compare( state, instr, Expr::Op::Distinct );
        }
        case Opcode::LESS:
        {
            const auto op = is_signed ? Expr::Op::Slt : Expr::Op::Ult;
            return compare( state, instr, op );
        }
        case Opcode::LESS_EQUAL:
        {
            const auto op = is_signed ? Expr::Op::Sle : Expr::Op::Ule;
            return compare( state, instr, op );
        }
        case Opcode::GREATER:
        {
            const auto op = is_signed ? Expr::Op::Sgt : Expr::Op::Ugt;
            return compare( state, instr, op );
        }
        case Opcode::GREATER_EQUAL:
        {
            const auto op = is_signed ? Expr::Op::Sge : Expr::Op::Uge;
            return compare( state, instr, op );
        }

        case Opcode::EXTEND:
        {
            return convert( state, instr, Opcode::EXTEND );
        }
        case Opcode::TRUNCATE:
        {
            return convert( state, instr, Opcode::TRUNCATE );
        }
        case Opcode::P2I:
        {
            return convert( state, instr, Opcode::P2I );
        }
        case Opcode::I2P:
        {
            return convert( state, instr, Opcode::I2P );
        }

        case Opcode::MOVEPTR:
        {
            const auto base = read_operand( state, instr, 1 );
            const auto count = read_operand( state, instr, 2 );
            const auto size = read_operand( state, instr, 3 );

            ASSERT( base.width() == _memory.layout().ptr_bits, "invalid pointer width" );
            ASSERT( count.width() == base.width() && size.width() == base.width(),
                "pointer arithmetic operands must have pointer width" );

            const auto offset = _ctx.make( Expr::Op::Mul, count, size );
            const auto value = _ctx.make( Expr::Op::Add, base, offset ).simplify();

            write_operand( state, instr, 0, value );
            return Advance{};
        }

        case Opcode::JUMP:
        {
            return Jump{ block.successors().at( 0 ) };
        }

        case Opcode::BRANCH:
        {
            const auto value = read_operand( state, instr, 0 );
            const auto zero = _ctx.bv_val( 0, value.width() );

            return Branch{ _ctx.make( Expr::Op::Distinct, value, zero ).simplify(),
                block.successors().at( 0 ), block.successors().at( 1 ) };
        }

        case Opcode::CALL:
        {
            if ( instr.descriptors().at( 0 ) != Descriptor::FUNCTION )
                throw UNSUPPORTED( "indirect calls" );

            std::vector< Expr > args;
            for ( u64 i = 1; i < instr.operands().size(); ++i )
                args.push_back( read_operand( state, instr, i ) );

            return Call{ instr.operands().at( 0 ), std::move( args ) };
        }

        default:
        {
            throw UNSUPPORTED( "instruction opcode: ", static_cast< unsigned >( instr.opcode() ) );
        }
    }
}

} // namespace sala::sym::exec::instr
