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

Result Evaluator::step( State &state )
{
    if ( state.frames.empty() )
        throw ERROR( "instruction evaluation requires a frame" );

    const auto &frame = state.frame();

    const auto &function = _program.functions().at( frame.function );
    const auto &block = function.basic_blocks().at( frame.block );
    const auto &instr = block.instructions().at( frame.instruction );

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

        case Opcode::JUMP:
        {
            return Jump{ block.successors().at( 0 ) };
        }

        case Opcode::BRANCH:
        {
            const auto value = read_operand( state, instr, 0 );
            const auto zero = _ctx.bv_val( 0, value.width() );

            return Branch{ _ctx.make( Expr::Op::Distinct, value, zero ),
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
