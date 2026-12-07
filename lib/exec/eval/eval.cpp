#include "exec/eval/eval.hpp"
#include "exec/eval/native.hpp"
#include "expr/context.hpp"
#include "smt/error.hpp"

#include <algorithm>
#include <limits>

namespace sala::sym::exec::eval
{
namespace
{

void reject_floating( const Instr &instr, const char *operation )
{
    const auto mod = instr.modifier();
    if ( mod == Modifier::FLOATING || mod == Modifier::FLOATING_UNORDERED )
        throw UNSUPPORTED( "floating-point ", operation );
}

void check_widths( const Expr &lhs, const Expr &rhs )
{
    ASSERT( lhs.is_bv() && rhs.is_bv() && lhs.width() == rhs.width(),
        "operands must be bitvectors of equal width" );
}

struct Inputs
{
    u64 first;
    u64 end;
};

Inputs inputs( const Instr &instr )
{
    switch ( instr.opcode() )
    {
        case Opcode::NOP:
        case Opcode::HALT:
        case Opcode::RET:
        case Opcode::JUMP:
        case Opcode::ADDRESS:
        case Opcode::STACKSAVE:
            return { 0, 0 };

        case Opcode::LOAD:
        case Opcode::COPY:
        case Opcode::MALLOC:
            return { 1, 2 };

        case Opcode::FREE:
        case Opcode::BRANCH:
        case Opcode::STACKRESTORE:
            return { 0, 1 };

        case Opcode::STORE:
            return { 0, 2 };

        case Opcode::MEMCPY:
        case Opcode::MEMMOVE:
        case Opcode::MEMSET:
            return { 0, 3 };

        case Opcode::MOVEPTR:
            return { 1, 4 };

        case Opcode::ALIGNED_MALLOC:
            if ( instr.operands().size() != 3 || instr.modifier() != Modifier::NONE )
                throw UNSUPPORTED( "invalid ALIGNED_MALLOC instruction" );
            return { 1, 3 };

        case Opcode::ALLOCA:
            return { 1, 3 };

        case Opcode::CALL:
        {
            if ( instr.descriptors().at( 0 ) != Descriptor::FUNCTION )
                throw UNSUPPORTED( "indirect calls" );

            return { 1, instr.operands().size() };
        }

        case Opcode::NEG:
        {
            if ( instr.modifier() != Modifier::FLOATING )
                throw UNSUPPORTED( "NEG requires a floating modifier" );

            return { 1, 2 };
        }

        case Opcode::ADD:
        case Opcode::SUB:
        case Opcode::MUL:
        case Opcode::DIV:
        {
            if ( instr.modifier() == Modifier::FLOATING_UNORDERED )
                throw UNSUPPORTED( "unordered modifier on arithmetic" );

            return { 1, 3 };
        }

        case Opcode::AND:
        case Opcode::OR:
        case Opcode::XOR:
        case Opcode::SHL:
        case Opcode::SHR:
        {
            reject_floating( instr, "arithmetic" );
            return { 1, 3 };
        }

        case Opcode::REM:
        {
            reject_floating( instr, "division" );
            return { 1, 3 };
        }

        case Opcode::EQUAL:
        case Opcode::UNEQUAL:
        case Opcode::LESS:
        case Opcode::LESS_EQUAL:
        case Opcode::GREATER:
        case Opcode::GREATER_EQUAL:
        case Opcode::ISNAN:
            return { 1, 3 };

        case Opcode::EXTEND:
        case Opcode::TRUNCATE:
        {
            if ( instr.modifier() == Modifier::FLOATING_UNORDERED )
                throw UNSUPPORTED( "unordered modifier on conversion" );

            return { 1, 2 };
        }

        case Opcode::F2I:
        case Opcode::I2F:
        {
            if ( instr.modifier() != Modifier::SIGNED
                    && instr.modifier() != Modifier::UNSIGNED )
            {
                throw UNSUPPORTED( "integer/FP conversion requires"
                    " signed or unsigned modifier" );
            }

            return { 1, 2 };
        }

        case Opcode::P2I:
        case Opcode::I2P:
        {
            reject_floating( instr, "conversion" );
            return { 1, 2 };
        }

        default:
        {
            throw UNSUPPORTED( "instruction opcode: ",
                static_cast< unsigned >( instr.opcode() ) );
        }
    }
}

template< typename T >
T *take_success( MemoryOutcome< T > &arm, Outcomes &out )
{
    if ( arm.result.has_value() )
        return &arm.result.value();

    out.push_back( { arm.state, GuardedError{
        std::move( arm.result.error() ), std::move( arm.guard ) } } );

    return nullptr;
}

void finish( MemoryOutcomes< Unit > arms, Outcomes &out )
{
    for ( auto &arm : arms )
    {
        if ( take_success( arm, out ) )
            out.push_back( { arm.state, Advance{} } );
    }
}

template< typename Action >
void on_state( State &state, Expr::Context &ctx, Outcomes &out, Action &&action )
{
    try
    {
        action();
    }
    catch ( const exc::Unsupported &error )
    {
        out.push_back( { &state, GuardedError{
            mem::Unsupported( error.what() ), ctx.bool_val( true ) } } );
    }
    catch ( const smt::Unsupported &error )
    {
        out.push_back( { &state, GuardedError{
            mem::Unsupported( error.what() ), ctx.bool_val( true ) } } );
    }
    catch ( const smt::BackendFailure &error )
    {
        out.push_back( { &state, GuardedError{
            mem::SolverFailure( error.what() ), ctx.bool_val( true ) } } );
    }
}

} // namespace

u64 Evaluator::operand_size( const State &state,
    const Instr &instr, u64 operand ) const
{
    return _program.operand_size( state.frame().loc.func, instr, operand );
}

Expr Evaluator::operand_address( const State &state,
    const Instr &instr, u64 operand ) const
{
    const auto index = instr.operands().at( operand );

    switch ( instr.descriptors().at( operand ) )
    {
        case Descriptor::LOCAL:
            return state.frame().local_address( index );
        case Descriptor::PARAMETER:
            return state.frame().parameter_address( index );
        case Descriptor::STATIC:
            return state.statics.at( index );
        case Descriptor::CONSTANT:
            return state.constants.at( index );
        case Descriptor::FUNCTION:
            throw UNSUPPORTED( "function operand has no memory address" );
    }

    UNREACHABLE();
}

std::vector< Evaluator::OperandPath > Evaluator::read_operands(
    State &state, const Instr &instr, u64 first, u64 end, Outcomes &out )
{
    std::vector< OperandPath > paths{ { &state, {} } };

    for ( u64 i = first; i < end && !paths.empty(); ++i )
    {
        std::vector< OperandPath > next;

        for ( const auto &path : paths )
            read_operand( path, instr, i, next, out );

        paths = std::move( next );
    }

    return paths;
}

void Evaluator::read_operand( const OperandPath &path, const Instr &instr,
    u64 operand, std::vector< OperandPath > &next, Outcomes &out )
{
    on_state( *path.state, _ctx, out, [ & ]
    {
        const auto address = operand_address( *path.state, instr, operand );
        const auto size = operand_size( *path.state, instr, operand );

        auto arms = _memory.load( *path.state, address, size );
        for ( auto &arm : arms )
        {
            if ( auto *value = take_success( arm, out ) )
            {
                auto &success = next.emplace_back( arm.state, path.values );
                success.values.push_back( std::move( *value ) );
            }
        }
    } );
}

Expr Evaluator::destination_address( const State &state,
    const Instr &instr ) const
{
    const auto desc = instr.descriptors().at( 0 );
    if ( desc == Descriptor::FUNCTION || ( desc == Descriptor::CONSTANT
            && !_program.is_initializer( state.frame().loc.func ) ) )
        throw ERROR( "instruction destination is not writable" );

    return operand_address( state, instr, 0 );
}

void Evaluator::write( State &state, const Instr &instr,
    const Expr &value, Outcomes &out )
{
    const auto address = destination_address( state, instr );
    const auto size = operand_size( state, instr, 0 );

    finish( _memory.store( state, address, size, value ), out );
}

void Evaluator::load( State &state, const Instr &instr,
    const Expr &address, Outcomes &out )
{
    const auto size = operand_size( state, instr, 0 );
    auto arms = _memory.load( state, address, size );

    for ( auto &arm : arms )
    {
        if ( auto *value = take_success( arm, out ) )
        {
            on_state( *arm.state, _ctx, out, [ & ]()
                { write( *arm.state, instr, *value, out ); } );
        }
    }
}

void Evaluator::allocate( State &state, const Instr &instr,
    mem::AllocRequest request, const Expr &failure_guard, Outcomes &out )
{
    if ( operand_size( state, instr, 0 ) != _memory.layout().ptr_bits / 8 )
        throw UNSUPPORTED( "allocation destination must have pointer width" );

    if ( request.duration == mem::StorageDuration::Heap )
    {
        for ( auto &outcome : _memory.allocate_heap( state, request, failure_guard ) )
        {
            if ( auto *pointer = take_success( outcome, out ) )
            {
                on_state( *outcome.state, _ctx, out, [ & ]()
                    { write( *outcome.state, instr, *pointer, out ); } );
            }
        }

        return;
    }

    if ( request.duration == mem::StorageDuration::Stack )
        request.scope = state.new_scope();

    auto outcomes = _memory.allocate( state, request, failure_guard );

    for ( auto &outcome : outcomes )
    {
        if ( auto *allocation = take_success( outcome, out ) )
        {
            if ( request.scope )
                outcome.state->frame().dynamic_scopes.push_back( *request.scope );

            on_state( *outcome.state, _ctx, out, [ & ]()
                { write( *outcome.state, instr, allocation->base, out ); } );
        }
    }
}

void Evaluator::allocate_aligned_heap( State &state, const Instr &instr,
    const Expr &alignment, const Expr &size, Outcomes &out )
{
    const auto bits = _memory.layout().ptr_bits;
    if ( operand_size( state, instr, 0 ) != bits / 8 || alignment.width() != bits
            || size.width() != bits )
        throw UNSUPPORTED( "ALIGNED_MALLOC requires pointer-width operands" );

    const auto a = alignment.simplify().numeral_u64();
    if ( !a )
        throw UNSUPPORTED( "symbolic ALIGNED_MALLOC alignment" );
    if ( *a == 0 || ( *a & ( *a - 1 ) ) != 0 )
        return write( state, instr, _memory.null_ptr(), out );

    const auto zero = _ctx.bv_zero( bits );
    const auto mask = _ctx.bv_val( *a - 1, bits );
    const auto invalid = ( ( size == zero ) || ( ( size & mask ) != zero ) ).simplify();
    mem::AllocRequest request{ .size = size, .alignment = *a };
    allocate( state, instr, std::move( request ), invalid, out );
}

void Evaluator::allocate_stack( State &state, const Instr &instr,
    const Expr &count, const Expr &size, Outcomes &out )
{
    const auto bits = _memory.layout().ptr_bits;
    const auto width = std::max( bits, count.width() + size.width() );

    const auto product = ( zext( count, width - count.width() )
        * zext( size, width - size.width() ) ).simplify();

    const auto overflow = ugt( product,
        _ctx.bv_val( _memory.layout().max(), width ) ).simplify();

    mem::AllocRequest request
    {
        .size = extract( product, bits - 1, 0 ).simplify(),
        .duration = mem::StorageDuration::Stack
    };

    allocate( state, instr, std::move( request ), overflow, out );
}

void Evaluator::save_stack( State &state, const Instr &instr, Outcomes &out )
{
    const auto bits = _memory.layout().ptr_bits;
    if ( operand_size( state, instr, 0 ) != bits / 8 )
        throw UNSUPPORTED( "stack checkpoint destination must have pointer width" );

    const auto token = state.new_stack_token( _memory.layout().max() );
    if ( !token )
    {
        out.push_back( { &state, GuardedError{ mem::ResourceLimit(
            "stack checkpoint tokens exhausted" ), _ctx.TRUE } } );

        return;
    }

    const StackCheckpoint checkpoint{ *token,
        state.frame().dynamic_scopes.size() };

    Outcomes written;
    write( state, instr, _ctx.bv_val( *token, bits ), written );

    for ( auto &arm : written )
    {
        if ( std::holds_alternative< Advance >( arm.result ) )
            arm.state->frame().checkpoints.push_back( checkpoint );
        out.push_back( std::move( arm ) );
    }
}

QueryResult< Expr > Evaluator::quotient( const State &state,
    const Expr &lhs, const Expr &rhs, Expr::Op op )
{
    check_widths( lhs, rhs );

    Opcode opcode;
    switch ( op )
    {
        case Expr::Op::UDiv:
        case Expr::Op::SDiv: opcode = Opcode::DIV; break;
        case Expr::Op::URem:
        case Expr::Op::SRem: opcode = Opcode::REM; break;
        default: UNREACHABLE();
    }

    const bool sign = op == Expr::Op::SDiv || op == Expr::Op::SRem;
    if ( auto value = native_binary( opcode, sign, lhs, rhs ) )
        return *value;

    auto impossible = [ & ]( const Expr &bad ) -> QueryResult< bool >
    {
        if ( bad.simplify().is_false() )
            return true;

        return _memory.prove_on_path( state, !bad );
    };

    const auto zero = _ctx.bv_zero( rhs.width() );
    const auto nonzero = impossible( rhs == zero );
    if ( nonzero.is_failure() )
        return nonzero.failure();

    if ( !nonzero.has_value() || !nonzero.value() )
        throw UNSUPPORTED( "division with a possibly zero divisor" );

    if ( op == Expr::Op::SDiv || op == Expr::Op::SRem )
    {
        const auto one   = _ctx.bv_one( lhs.width() );
        const auto ones  = _ctx.bv_ones( lhs.width() );
        const auto shift = _ctx.bv_val( lhs.width() - 1, lhs.width() );

        const auto overflow = ( ( lhs == shl( one, shift ) ) && ( rhs == ones ) );

        const auto safe = impossible( overflow );
        if ( safe.is_failure() )
            return safe.failure();

        if ( !safe.has_value() || !safe.value() )
            throw UNSUPPORTED( "signed division with possible overflow" );
    }

    switch ( op )
    {
        case Expr::Op::UDiv: return udiv( lhs, rhs ).simplify();
        case Expr::Op::SDiv: return sdiv( lhs, rhs ).simplify();
        case Expr::Op::URem: return urem( lhs, rhs ).simplify();
        case Expr::Op::SRem: return srem( lhs, rhs ).simplify();
        default: UNREACHABLE();
    }
}

Expr Evaluator::conversion( const State &state,
    const Instr &instr, const Expr &value, Opcode opcode )
{
    const auto bytes = operand_size( state, instr, 0 );
    ASSERT( bytes > 0 && bytes <= std::numeric_limits< u32 >::max() / 8,
        "conversion destination width is invalid" );

    const u64 target = bytes * 8;
    const auto source = value.width();
    if ( opcode == Opcode::EXTEND )
        ASSERT( target > source, "EXTEND must increase the width" );

    if ( opcode == Opcode::TRUNCATE )
        ASSERT( target < source, "TRUNCATE must decrease the width" );

    if ( instr.modifier() == Modifier::FLOATING )
    {
        const auto floating = fp_from_bits( value, floating_sort( source ) );
        const auto converted = fp_convert( floating, floating_sort( target ) );
        return fp_to_bits( converted ).simplify();
    }

    const bool sign_extend = opcode == Opcode::EXTEND
        && instr.modifier() == Modifier::SIGNED;
    if ( auto converted = native_resize( value, target, sign_extend ) )
        return *converted;

    Expr converted = value;
    if ( target < source )
    {
        converted = extract( value, target - 1, 0 );
    }
    else if ( target > source )
    {
        converted = sign_extend
            ? sext( value, target - source )
            : zext( value, target - source );
    }

    return converted.simplify();
}

void Evaluator::evaluate( State &state,
    const Instr &instr, Values &v, Outcomes &out )
{
    using Op = Expr::Op;
    const auto opcode = instr.opcode();
    const bool sign = instr.modifier() == Modifier::SIGNED;
    const bool floating = instr.modifier() == Modifier::FLOATING
        || instr.modifier() == Modifier::FLOATING_UNORDERED;

    auto complete = [ & ]( Result result )
    {
        out.push_back( { &state, std::move( result ) } );
    };

    auto save = [ & ]( const Expr &value )
    {
        write( state, instr, value, out );
    };

    auto divide = [ & ]( Expr::Op op )
    {
        const auto value = quotient( state, v[ 0 ], v[ 1 ], op );
        if ( value.is_failure() )
            return complete( GuardedError{ to_incomplete( value.failure() ), _ctx.TRUE } );

        ASSERT( value.has_value(), "division safety did not return a value or failure" );
        save( value.value() );
    };

    using Binary = Expr ( * )( const Expr &, const Expr & );
    auto binary = [ & ]( Binary operation )
    {
        check_widths( v[ 0 ], v[ 1 ] );
        if ( floating )
            save( floating_arithmetic( opcode, v[ 0 ], v[ 1 ] ) );
        else if ( auto value = native_binary( opcode, sign, v[ 0 ], v[ 1 ] ) )
            save( *value );
        else
            save( operation( v[ 0 ], v[ 1 ] ).simplify() );
    };

    auto predicate = [ & ]( const Expr &condition )
    {
        ASSERT( operand_size( state, instr, 0 ) == 1,
            "comparison result must be one byte" );

        save( ite( condition, _ctx.bv_one( 8 ), _ctx.bv_zero( 8 ) ).simplify() );
    };

    auto compare = [ & ]( Binary operation )
    {
        check_widths( v[ 0 ], v[ 1 ] );
        if ( !floating )
        {
            if ( auto value = native_binary( opcode, sign, v[ 0 ], v[ 1 ] ) )
            {
                ASSERT( operand_size( state, instr, 0 ) == 1,
                    "comparison result must be one byte" );
                return save( *value );
            }
        }

        predicate( floating
            ? floating_compare( instr, v[ 0 ], v[ 1 ] )
            : operation( v[ 0 ], v[ 1 ] ) );
    };

    switch ( opcode )
    {
        case Opcode::NOP:  return complete( Advance{} );
        case Opcode::HALT: return complete( Halt{} );
        case Opcode::RET:  return complete( Return{} );
        case Opcode::JUMP:
        {
            const auto &block = _program.block( state.frame().loc );
            return complete( Jump{ block.successors().at( 0 ) } );
        }
        case Opcode::BRANCH:
        {
            const auto &block = _program.block( state.frame().loc );
            const auto zero   = _ctx.bv_zero( v[ 0 ].width() );

            auto condition = ( v[ 0 ] != zero ).simplify();
            const auto first  = block.successors().at( 0 );
            const auto second = block.successors().at( 1 );

            return complete( Branch{ std::move( condition ), first, second } );
        }
        case Opcode::CALL:
        {
            const auto operand = instr.operands().at( 0 );
            return complete( Call{ operand, std::move( v ) } );
        }

        case Opcode::ADDRESS: return save( operand_address( state, instr, 1 ) );
        case Opcode::COPY:    return save( v[ 0 ] );
        case Opcode::LOAD:    return load( state, instr, v[ 0 ], out );
        case Opcode::MALLOC:
        {
            mem::AllocRequest request{ .size = v[ 0 ] };
            return allocate( state, instr, std::move( request ), _ctx.FALSE, out );
        }
        case Opcode::ALIGNED_MALLOC:
            return allocate_aligned_heap( state, instr, v[ 0 ], v[ 1 ], out );
        case Opcode::ALLOCA:
        {
            return allocate_stack( state, instr, v[ 0 ], v[ 1 ], out );
        }
        case Opcode::STACKSAVE:
        {
            return save_stack( state, instr, out );
        }
        case Opcode::STACKRESTORE:
        {
            if ( v[ 0 ].width() != _memory.layout().ptr_bits )
                throw UNSUPPORTED( "stack checkpoint token must have pointer width" );

            return finish( _memory.restore_stack( state, v[ 0 ] ), out );
        }
        case Opcode::STORE:
        {
            const auto size = operand_size( state, instr, 1 );
            return finish( _memory.store( state, v[ 0 ], size, v[ 1 ] ), out );

        }
        case Opcode::MEMCPY:
        case Opcode::MEMMOVE:
        {
            const auto overlap = opcode == Opcode::MEMCPY
                ? mem::OverlapPolicy::Disallow
                : mem::OverlapPolicy::Allow;

            auto copy = _memory.copy( state, v[ 0 ], v[ 1 ], v[ 2 ], overlap );
            return finish( std::move( copy ), out );
        }
        case Opcode::MEMSET:
        {
            return finish( _memory.fill( state, v[ 0 ], v[ 1 ], v[ 2 ] ), out );
        }
        case Opcode::FREE:
        {
            return finish( _memory.deallocate( state, v[ 0 ] ), out );
        }
        case Opcode::MOVEPTR:
        {
            const auto width = v[ 0 ].width();
            ASSERT( width == _memory.layout().ptr_bits, "invalid pointer width" );
            ASSERT( v[ 1 ].width() == width && v[ 2 ].width() == width,
                "pointer arithmetic operands must have pointer width" );

            const auto offset = v[ 1 ] * v[ 2 ];
            return save( ( v[ 0 ] + offset ).simplify() );
        }

        case Opcode::ADD: return binary( operator+ );
        case Opcode::SUB: return binary( operator- );
        case Opcode::MUL: return binary( operator* );
        case Opcode::AND: return binary( operator& );
        case Opcode::OR:  return binary( operator| );
        case Opcode::XOR: return binary( operator^ );
        case Opcode::SHL: return binary( shl );
        case Opcode::SHR: return binary( sign ? ashr : lshr );

        case Opcode::NEG:
        {
            const auto width = v[ 0 ].width();
            (void) floating_sort( width );
            const auto mask = _ctx.bv_val( u64( 1 ) << ( width - 1 ), width );

            return save( ( v[ 0 ] ^ mask ).simplify() );
        }
        case Opcode::ISNAN:
        {
            check_widths( v[ 0 ], v[ 1 ] );
            const auto sort = floating_sort( v[ 0 ].width() );

            return predicate( fp_is_nan( fp_from_bits( v[ 0 ], sort ) )
                || fp_is_nan( fp_from_bits( v[ 1 ], sort ) ) );
        }
        case Opcode::DIV:
        {
            if ( floating )
                return binary( operator/ );

            const auto op = sign ? Op::SDiv : Op::UDiv;
            return divide( op );
        }
        case Opcode::REM:
        {
            const auto op = sign ? Op::SRem : Op::URem;
            return divide( op );
        }

        case Opcode::EQUAL:         return compare( eq );
        case Opcode::UNEQUAL:       return compare( distinct );
        case Opcode::LESS:          return compare( sign ? slt : ult );
        case Opcode::LESS_EQUAL:    return compare( sign ? sle : ule );
        case Opcode::GREATER:       return compare( sign ? sgt : ugt );
        case Opcode::GREATER_EQUAL: return compare( sign ? sge : uge );

        case Opcode::I2F:
            return save( integer_to_floating( state, instr, v[ 0 ] ) );
        case Opcode::F2I:
            return complete( floating_to_integer( state, instr, v[ 0 ] ) );

        case Opcode::EXTEND:
        case Opcode::TRUNCATE:
        case Opcode::P2I:
        case Opcode::I2P:
            return save( conversion( state, instr, v[ 0 ], opcode ) );

        default:
            UNREACHABLE();
    }
}

Outcomes Evaluator::step( State &state )
{
    ASSERT( state.depth != std::numeric_limits< u64 >::max() );
    ++state.depth;

    if constexpr ( Statistics::enabled )
        ++_stats.instructions;

    Outcomes out;
    on_state( state, _ctx, out, [ & ]
    {
        ASSERT( !state.frames.empty(), "instruction evaluation requires a frame" );

        const auto &instr = _program.instr( state.frame().loc );
        const auto [ first, end ] = inputs( instr );

        auto operand_paths = read_operands( state, instr, first, end, out );

        for ( auto &[ child, values ] : operand_paths )
        {
            on_state( *child, _ctx, out, [ & ]()
                { evaluate( *child, instr, values, out ); } );
        }
    } );

    return out;
}

} // namespace sala::sym::exec::eval
