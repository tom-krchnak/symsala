#include "exec/branch/pure_return.hpp"
#include "exec/branch/fold_checks.hpp"
#include "exec/branch/fold_memory.hpp"
#include "exec/exec.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <map>
#include <set>

namespace sala::sym::exec
{
namespace
{

bool comparison( Opcode op )
{
    return op == Opcode::EQUAL || op == Opcode::UNEQUAL || op == Opcode::LESS
        || op == Opcode::LESS_EQUAL || op == Opcode::GREATER
        || op == Opcode::GREATER_EQUAL;
}

bool binary( Opcode op )
{
    return op == Opcode::ADD || op == Opcode::SUB || op == Opcode::MUL
        || op == Opcode::AND || op == Opcode::OR || op == Opcode::XOR
        || op == Opcode::SHL || op == Opcode::SHR;
}

opt< std::pair< u32, u32 > > unique_return( const Program &program, u32 function )
{
    const auto &blocks = program.function( function ).basic_blocks();
    const fold::Checks checks( program, function );
    opt< std::pair< u32, u32 > > join;

    for ( u32 b = 0; b < blocks.size(); ++b )
    {
        const auto &is = blocks[ b ].instructions();
        ASSERT( !is.empty(), "basic block must have a terminator" );
        if ( is.back().opcode() != Opcode::RET )
            continue;

        const auto returned = checks.returned_byte( blocks[ b ] );
        if ( join || b == 0 || !returned )
            return {};

        join = std::make_pair( b, *returned );
    }

    return join;
}

opt< u32 > pure_write( const Program &program,
    const PureReturnAnalysis &analysis, u32 function, const Instr &i )
{
    const auto &locals = program.locals( function );
    const fold::Checks checks( program, function );
    const auto op = i.opcode();

    const auto arity = op == Opcode::MOVEPTR
        ? 4u : ( comparison( op ) || binary( op ) ? 3u : 2u );
    if ( !fold::has_arity( i, arity ) )
        return {};

    if ( op == Opcode::ADDRESS )
    {
        const bool invalid_address = !fold::matches( i, Opcode::ADDRESS,
                Modifier::NONE, { Descriptor::LOCAL, Descriptor::LOCAL } )
            || locals[ i.operands()[ 0 ] ].num_bytes() != program.num_cpu_bits() / 8;
        if ( invalid_address )
            return {};

        return i.operands()[ 0 ];
    }

    for ( u32 a = 0; a < arity; ++a )
    {
        if ( !checks.scalar_operand( i, a ) )
            return {};
    }

    if ( i.descriptors()[ 0 ] != Descriptor::LOCAL )
        return {};

    const auto bytes = program.operand_size( function, i, 0 );
    const auto source = program.operand_size( function, i, 1 );
    if ( op == Opcode::STORE )
    {
        const auto object = analysis.local_object( function, i.operands()[ 0 ] );
        const bool invalid_store = !object || i.modifier() != Modifier::NONE
            || bytes != program.num_cpu_bits() / 8 || locals[ *object ].num_bytes() != source;
        if ( invalid_store )
            return {};

        return *object;
    }

    if ( op == Opcode::LOAD )
    {
        if ( i.modifier() != Modifier::NONE || source != program.num_cpu_bits() / 8 )
            return {};
    }
    else if ( op == Opcode::COPY || op == Opcode::EXTEND || op == Opcode::TRUNCATE )
    {
        if ( !fold::valid_resize( op, i.modifier(), bytes, source ) )
            return {};
    }
    else if ( op == Opcode::MOVEPTR )
    {
        if ( i.modifier() != Modifier::NONE || bytes != program.num_cpu_bits() / 8 )
            return {};

        for ( u32 n = 1; n < 4; ++n )
        {
            if ( program.operand_size( function, i, n ) != bytes )
                return {};
        }
    }
    else if ( comparison( op ) || binary( op ) )
    {
        const bool invalid_modifier = !fold::integer_modifier( i.modifier() )
            && !( binary( op ) && i.modifier() == Modifier::NONE );
        if ( invalid_modifier )
            return {};

        const bool invalid_widths = source != program.operand_size( function, i, 2 )
            || bytes != ( comparison( op ) ? 1 : source );
        if ( invalid_widths )
            return {};
    }
    else
        return {};

    return i.operands()[ 0 ];
}

class PureEvaluation
{
    using Environment = fold::Environment;

    struct Arrival
    {
        Expr guard;
        Environment env;
    };

    const Program &_program;
    const PureReturnAnalysis &_analysis;
    const PureReturnAnalysis::Shape &_shape;
    const State &_state;
    Expr::Context &_ctx;
    fold::Memory &_memory;

    u32 _function;
    std::set< u32 > _writes;
    std::map< std::pair< u64, u64 >, u32 > _owned;
    std::vector< opt< Arrival > > _arrivals;

    opt< Expr > read( Descriptor descriptor, u32 id, const Environment &env )
    {
        return _memory.read( descriptor, id, env, _writes );
    }

    void publish( u32 b, const Expr &guard, const Environment &env )
    {
        if ( guard.is_false() )
            return;

        auto &slot = _arrivals[ b ];
        if ( !slot )
        {
            slot = Arrival{ guard, env };
            return;
        }

        for ( auto it = slot->env.begin(); it != slot->env.end(); )
        {
            const auto other = env.find( it->first );
            if ( other == env.end() )
                it = slot->env.erase( it );
            else
            {
                it->second = ite( guard, other->second, it->second ).simplify();
                ++it;
            }
        }

        slot->guard = ( slot->guard || guard ).simplify();
    }

    bool store_local( const Instr &i, const Expr &source, Environment &env )
    {
        const auto object = _analysis.local_object( _function, i.operands()[ 0 ] );
        const auto pointer = read( Descriptor::LOCAL, i.operands()[ 0 ], env );
        if ( !object || !pointer )
            return false;

        const auto a = pointer->numeral_u64();
        const auto expected = _state.frame().local_address( *object ).numeral_u64();
        if ( !a || !expected || *a != *expected )
            return false;

        env.insert_or_assign( *object, source );
        return true;
    }

    opt< Expr > load( const Expr &source, u64 bytes, const Environment &env )
    {
        const auto a = source.numeral_u64();
        if ( !a )
            return {};

        const auto object = _owned.find( { *a, bytes } );
        if ( object != _owned.end() && _writes.contains( object->second ) )
        {
            const auto found = env.find( object->second );
            if ( found == env.end() )
                return {};

            return found->second;
        }

        return _memory.probe( source, bytes );
    }

    opt< Expr > calculate( const Instr &i, const Expr &source, const Environment &env )
    {
        const auto rhs = read( i.descriptors()[ 2 ], i.operands()[ 2 ], env );
        if ( !rhs )
            return {};

        const bool sign = i.modifier() == Modifier::SIGNED;
        Expr condition = _ctx.FALSE;
        switch ( i.opcode() )
        {
            case Opcode::MOVEPTR:
            {
                const auto stride = read( i.descriptors()[ 3 ], i.operands()[ 3 ], env );
                if ( !stride )
                    return {};

                return ( source + *rhs * *stride ).simplify();
            }
            case Opcode::ADD:
                return source + *rhs;
            case Opcode::SUB:
                return source - *rhs;
            case Opcode::MUL:
                return source * *rhs;
            case Opcode::AND:
                return source & *rhs;
            case Opcode::OR:
                return source | *rhs;
            case Opcode::XOR:
                return source ^ *rhs;
            case Opcode::SHL:
                return shl( source, *rhs );
            case Opcode::SHR:
                return sign ? ashr( source, *rhs ) : lshr( source, *rhs );
            case Opcode::EQUAL:
                condition = source == *rhs;
                break;
            case Opcode::UNEQUAL:
                condition = source != *rhs;
                break;
            case Opcode::LESS:
                condition = sign ? slt( source, *rhs ) : ult( source, *rhs );
                break;
            case Opcode::LESS_EQUAL:
                condition = sign ? sle( source, *rhs ) : ule( source, *rhs );
                break;
            case Opcode::GREATER:
                condition = sign ? sgt( source, *rhs ) : ugt( source, *rhs );
                break;
            case Opcode::GREATER_EQUAL:
                condition = sign ? sge( source, *rhs ) : uge( source, *rhs );
                break;
            default:
                return {};
        }

        return ite( condition, _ctx.bv_one( 8 ), _ctx.bv_zero( 8 ) );
    }

    bool evaluate_instruction( const Instr &i, Environment &env )
    {
        const auto op = i.opcode();
        if ( op == Opcode::ADDRESS )
        {
            env.insert_or_assign( i.operands()[ 0 ],
                _state.frame().local_address( i.operands()[ 1 ] ) );

            return true;
        }

        const auto source = read( i.descriptors()[ 1 ], i.operands()[ 1 ], env );
        if ( !source )
            return false;

        const auto bytes = _program.locals( _function )[ i.operands()[ 0 ] ].num_bytes();
        if ( op == Opcode::STORE )
            return store_local( i, *source, env );

        opt< Expr > value = *source;
        if ( op == Opcode::LOAD )
            value = load( *source, bytes, env );
        else if ( op == Opcode::COPY )
            ;
        else if ( op == Opcode::EXTEND )
        {
            value = i.modifier() == Modifier::SIGNED
                ? sext( *source, bytes * 8 - source->width() )
                : zext( *source, bytes * 8 - source->width() );
        }
        else if ( op == Opcode::TRUNCATE )
            value = source->extract( bytes * 8 - 1, 0 );
        else
            value = calculate( i, *source, env );

        if ( !value )
            return false;

        env.insert_or_assign( i.operands()[ 0 ], value->simplify() );
        return true;
    }

    bool evaluate_block( u32 b )
    {
        if ( !_arrivals[ b ] )
            return true;

        auto current = std::move( *_arrivals[ b ] );
        auto &env = current.env;
        const auto &bb = _program.block( _function, b );
        const auto &is = bb.instructions();

        for ( u64 k = 0; k + 1 < is.size(); ++k )
        {
            if ( !evaluate_instruction( is[ k ], env ) )
                return false;
        }

        if ( is.back().opcode() == Opcode::JUMP )
            publish( bb.successors()[ 0 ], current.guard, env );
        else
        {
            const auto value = read( Descriptor::LOCAL, is.back().operands()[ 0 ], env );
            if ( !value )
                return false;

            const auto cond = ( *value != _ctx.bv_zero( value->width() ) ).simplify();
            const auto &succ = bb.successors();

            publish( succ[ 0 ], ( current.guard && !cond ).simplify(), env );
            publish( succ[ 1 ], ( current.guard && cond ).simplify(), env );
        }

        return true;
    }

  public:
    PureEvaluation( const Program &program, const PureReturnAnalysis &analysis,
            const PureReturnAnalysis::Shape &shape, const State &state,
            Expr::Context &ctx, fold::Memory &memory )
        : _program( program )
        , _analysis( analysis )
        , _shape( shape )
        , _state( state )
        , _ctx( ctx )
        , _memory( memory )
        , _function( state.frame().loc.func )
        , _writes( shape.writes.begin(), shape.writes.end() )
        , _arrivals( program.function( _function ).basic_blocks().size() )
    {
        const auto &locals = program.locals( _function );
        for ( u32 l = 0; l < locals.size(); ++l )
        {
            const auto a = state.frame().local_address( l ).numeral_u64();
            if ( a && locals[ l ].num_bytes() && locals[ l ].num_bytes() <= 8 )
                _owned.emplace( std::make_pair( *a, locals[ l ].num_bytes() ), l );
        }
    }

    opt< Expr > evaluate( const eval::Branch &branch )
    {
        publish( branch.false_block, !branch.condition, {} );
        publish( branch.true_block, branch.condition, {} );

        for ( const auto b : _shape.order )
        {
            if ( !evaluate_block( b ) )
                return {};
        }

        if ( !_arrivals[ _shape.join ] )
            return {};

        const auto &env = _arrivals[ _shape.join ]->env;
        const auto found = env.find( _shape.destination );
        if ( found == env.end() )
            return {};

        return found->second;
    }
};

} // namespace

const PureReturnAnalysis::Shape *PureReturnAnalysis::find( ProgramLocation loc )
{
    const auto &blocks = _program.function( loc.func ).basic_blocks();
    ASSERT( loc.block < blocks.size(), "block id is out of bounds" );
    ASSERT( loc.instr < blocks[ loc.block ].instructions().size(),
        "instruction id is out of bounds" );

    if ( loc.block != 0 || loc.instr + 1 != blocks[ 0 ].instructions().size() )
        return nullptr;

    auto &entry = _cache.at( loc.func );
    if ( !entry.analyzed )
    {
        entry.shape = recognize( loc );
        entry.analyzed = true;
    }

    return entry.shape ? &*entry.shape : nullptr;
}

opt< u32 > PureReturnAnalysis::local_object( u32 function, u32 pointer ) const
{
    return fold::Checks( _program, function ).addressed_local( pointer );
}

opt< PureReturnAnalysis::Shape > PureReturnAnalysis::recognize(
    ProgramLocation loc ) const
{
    const auto &blocks = _program.function( loc.func ).basic_blocks();
    const fold::Checks checks( _program, loc.func );
    if ( blocks[ 0 ].instructions().back().opcode() != Opcode::BRANCH )
        return {};

    ASSERT( blocks[ 0 ].successors().size() == 2, "BRANCH must have two successors" );
    const auto join = unique_return( _program, loc.func );
    if ( !join )
        return {};

    Shape shape{};
    shape.join = join->first;
    shape.destination = join->second;

    std::set< u32 > writes;
    std::vector< u8 > color( blocks.size() );
    std::vector< u64 > cost( blocks.size() );
    u32 total = 0;

    std::function< bool( u32 ) > visit = [ & ]( u32 b )
    {
        ASSERT( b < blocks.size(), "block id is out of bounds" );
        if ( b == shape.join )
            return true;

        if ( b == 0 || color[ b ] == 1 )
            return false;

        if ( color[ b ] == 2 )
            return true;

        color[ b ] = 1;
        const auto &bb = blocks[ b ];
        const auto &is = bb.instructions();
        ASSERT( !is.empty(), "basic block must have a terminator" );
        if ( ++total > 96 )
            return false;

        u32 instruction_count = is.size();
        for ( const auto prior : shape.order )
            instruction_count += blocks[ prior ].instructions().size();

        if ( is.size() > 512 || instruction_count > 512 )
            return false;

        for ( u64 k = 0; k + 1 < is.size(); ++k )
        {
            const auto written = pure_write( _program, *this, loc.func, is[ k ] );
            if ( !written )
                return false;

            writes.insert( *written );
        }

        if ( !checks.terminator( bb ) )
            return false;

        u64 remaining = 0;
        for ( const auto successor : bb.successors() )
        {
            if ( !visit( successor ) )
                return false;

            remaining = std::max( remaining, cost[ successor ] );
        }

        cost[ b ] = is.size() + remaining;
        color[ b ] = 2;
        shape.order.push_back( b );

        return true;
    };

    for ( const auto arm : blocks[ 0 ].successors() )
    {
        if ( !visit( arm ) )
            return {};

        shape.cost = std::max( shape.cost, cost[ arm ] );
    }

    u32 count = 0;
    for ( const auto b : shape.order )
        count += blocks[ b ].instructions().size();

    if ( count > 512 )
        return {};

    std::reverse( shape.order.begin(), shape.order.end() );
    shape.writes.assign( writes.begin(), writes.end() );

    return shape;
}

bool Executor::fold_pure_return( State &state, const eval::Branch &branch ) try
{
    const auto loc = state.frame().loc;
    const auto *shape = _pure_returns.find( loc );

    const bool cannot_fold = !shape || branch.condition.is_true()
        || branch.condition.is_false()
        || state.depth > std::numeric_limits< u64 >::max() - shape->cost;
    if ( cannot_fold )
        return false;

    const auto &root = _program.block( loc );
    ASSERT( root.successors()[ 0 ] == branch.false_block,
        "false branch target mismatch" );
    ASSERT( root.successors()[ 1 ] == branch.true_block,
        "true branch target mismatch" );

    fold::Memory scratch( _program, state, _memory, _ctx );
    PureEvaluation evaluation( _program, _pure_returns, *shape, state, _ctx, scratch );

    const auto result = evaluation.evaluate( branch );
    if ( !result || !scratch.can_omit_writes( shape->writes ) )
        return false;

    auto memory = _memory.probe_store( state, state.frame()
        .local_address( shape->destination ), 1, *result );
    if ( !memory )
        return false;

    const auto feasible = _queries.may_be_true_on_path( _ctx.TRUE, state.path_cond );
    if ( !feasible.has_value() || !feasible.value() )
        return false;

    state.mem = std::move( *memory );
    state.depth += shape->cost;

    if constexpr ( Statistics::enabled )
        _stats.eval.instructions += shape->cost;

    jump( state, shape->join );
    State *successors[ ] = { &state };
    update_search( state, successors );

    return true;
}
catch ( const exc::Unsupported & )
{
    return false;
}
catch ( const smt::Unsupported & )
{
    return false;
}
catch ( const smt::BackendFailure & )
{
    return false;
}

} // namespace sala::sym::exec
