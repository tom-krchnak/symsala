#include "exec/branch/bool_tail.hpp"
#include "exec/branch/fold_checks.hpp"
#include "exec/branch/fold_memory.hpp"
#include "exec/exec.hpp"

#include <algorithm>
#include <functional>
#include <limits>
#include <set>

namespace sala::sym::exec
{
namespace
{

opt< std::pair< u32, u32 > > boolean_join(
    const Program &program, ProgramLocation loc )
{
    const auto &blocks = program.function( loc.func ).basic_blocks();
    const auto &locals = program.locals( loc.func );

    for ( const auto arm : blocks[ loc.block ].successors() )
    {
        ASSERT( arm < blocks.size(), "branch target is out of bounds" );

        const auto &b = blocks[ arm ];
        const auto &is = b.instructions();
        const bool invalid_tail = is.size() != 2
            || is[ 0 ].opcode() != Opcode::COPY
            || is[ 0 ].descriptors()[ 0 ] != Descriptor::LOCAL
            || is[ 1 ].opcode() != Opcode::JUMP;
        if ( invalid_tail )
            continue;

        ASSERT( b.successors().size() == 1, "JUMP must have one successor" );
        const auto destination = is[ 0 ].operands()[ 0 ];
        ASSERT( destination < locals.size(), "local id is out of bounds" );
        if ( locals[ destination ].num_bytes() != 1 )
            continue;

        const auto join = b.successors()[ 0 ];
        ASSERT( join < blocks.size(), "jump target is out of bounds" );
        const bool invalid_join = join == loc.block
            || fold::Checks( program, loc.func )
                .returned_byte( blocks[ join ] ) != destination;
        if ( invalid_join )
            return {};

        return std::make_pair( join, destination );
    }

    return {};
}

opt< u32 > boolean_write( const Program &program,
    const BoolTailAnalysis &analysis, u32 function, const Instr &i )
{
    const fold::Checks checks( program, function );

    const auto &locals = program.locals( function );
    const auto op = i.opcode();

    const bool equality = op == Opcode::EQUAL || op == Opcode::UNEQUAL;
    const auto arity = equality ? 3u : 2u;

    const bool invalid_destination = !fold::has_arity( i, arity )
        || i.descriptors()[ 0 ] != Descriptor::LOCAL
        || !checks.scalar_local( i.operands()[ 0 ] );
    if ( invalid_destination )
        return {};

    const auto bytes = locals[ i.operands()[ 0 ] ].num_bytes();
    for ( u32 a = 1; a < arity; ++a )
    {
        if ( !checks.scalar_operand( i, a ) )
            return {};
    }

    const auto source_bytes = program.operand_size( function, i, 1 );
    if ( op == Opcode::LOAD )
    {
        if ( !analysis.local_byte( function, i ) )
            return {};
    }
    else if ( op == Opcode::COPY || op == Opcode::EXTEND || op == Opcode::TRUNCATE )
    {
        if ( !fold::valid_resize( op, i.modifier(), bytes, source_bytes ) )
            return {};
    }
    else if ( equality )
    {
        const bool invalid_comparison = i.modifier() != Modifier::UNSIGNED
            || bytes != 1 || source_bytes != program.operand_size( function, i, 2 )
            || i.descriptors()[ 2 ] != Descriptor::CONSTANT;
        if ( invalid_comparison )
            return {};

        const auto &c = program.constants()[ i.operands()[ 2 ] ].bytes();
        if ( std::any_of( c.begin(), c.end(), [ ]( u8 x ) { return x != 0; } ) )
            return {};
    }
    else
        return {};

    return i.operands()[ 0 ];
}

struct BooleanEvaluation
{
    const Program &_program;

    const BoolTailAnalysis &_analysis;
    const BoolTailAnalysis::Shape &_shape;

    const State &_state;
    Expr::Context &_ctx;
    fold::Memory &_memory;

    Expr _result;
    u32 _leaves = 0;
    u32 _steps = 0;

    opt< Expr > read( Descriptor desc, u32 id, const fold::Environment &env )
    {
        return _memory.read( desc, id, env );
    }

    opt< Expr > load_byte( const Instr &i, const Expr &source )
    {
        const auto object = _analysis.local_byte( _state.frame().loc.func, i );
        if ( !object )
            return {};

        const auto a = source.numeral_u64();
        const auto &local_address = _state.frame().local_address( *object );
        const auto expected = local_address.numeral_u64();

        if ( !a || !expected || *a != *expected )
            return {};

        return _memory.probe( source, 1 );
    }

    bool evaluate_instruction( const Instr &i, fold::Environment &env )
    {
        const auto source = read( i.descriptors()[ 1 ], i.operands()[ 1 ], env );
        if ( !source )
            return false;

        Expr value = *source;
        const auto &locals = _program.locals( _state.frame().loc.func );
        const auto bytes = locals[ i.operands()[ 0 ] ].num_bytes();

        switch ( i.opcode() )
        {
            case Opcode::LOAD:
            {
                const auto loaded = load_byte( i, *source );
                if ( !loaded )
                    return false;

                value = *loaded;
                break;
            }
            case Opcode::COPY:
                break;
            case Opcode::EXTEND:
            {
                value = i.modifier() == Modifier::SIGNED
                    ? sext( *source, bytes * 8 - source->width() )
                    : zext( *source, bytes * 8 - source->width() );
                break;
            }
            case Opcode::TRUNCATE:
            {
                value = source->extract( bytes * 8 - 1, 0 );
                break;
            }
            case Opcode::EQUAL:
            case Opcode::UNEQUAL:
            {
                const auto desc = i.descriptors()[ 2 ];
                const auto operand = i.operands()[ 2 ];
                const auto rhs = read( desc, operand, env );

                if ( !rhs )
                    return false;

                const auto condition = i.opcode() == Opcode::EQUAL
                    ? ( *source == *rhs )
                    : ( *source != *rhs );

                value = ite( condition, _ctx.bv_one( 8 ),
                    _ctx.bv_zero( 8 ) ).simplify();
                break;
            }
            default:
                return false;
        }

        env.insert_or_assign( i.operands()[ 0 ], value );
        return true;
    }

    bool merge_leaf( const fold::Environment &env, const Expr &guard )
    {
        const auto found = env.find( _shape.destination );
        if ( found == env.end() || ++_leaves > 32 )
            return false;

        _result = ite( guard, found->second, _result ).simplify();
        return true;
    }

    bool evaluate_block( u32 b, fold::Environment env, Expr guard )
    {
        if ( guard.is_false() )
            return true;

        if ( ++_steps > 96 )
            return false;

        if ( b == _shape.join )
            return merge_leaf( env, guard );

        const auto &bb = _program.block( _state.frame().loc.func, b );
        const auto &succ = bb.successors();
        const auto &is = bb.instructions();

        for ( u64 k = 0; k + 1 < is.size(); ++k )
        {
            if ( !evaluate_instruction( is[ k ], env ) )
                return false;
        }

        if ( is.back().opcode() == Opcode::JUMP )
            return evaluate_block( succ[ 0 ], std::move( env ), guard );

        const auto operand = is.back().operands()[ 0 ];
        const auto input = read( Descriptor::LOCAL, operand, env );
        if ( !input )
            return false;

        const auto &zero = _ctx.bv_zero( input->width() );
        const auto condition = ( *input != zero ).simplify();

        return evaluate_block( succ[ 0 ], env, ( guard && !condition ).simplify() )
            && evaluate_block( succ[ 1 ], std::move( env ), ( guard && condition ).simplify() );
    }

  public:

    BooleanEvaluation( const Program &program, const BoolTailAnalysis &analysis,
            const BoolTailAnalysis::Shape &shape, const State &state,
            Expr::Context &ctx, fold::Memory &memory )
        : _program( program )
        , _analysis( analysis )
        , _shape( shape )
        , _state( state )
        , _ctx( ctx )
        , _memory( memory )
        , _result( ctx.bv_zero( 8 ) )
    {}

    opt< Expr > evaluate( const eval::Branch &branch )
    {
        const auto &cond = branch.condition;
        const bool evaluation_failed = !evaluate_block( branch.false_block, {}, !cond )
            || !evaluate_block( branch.true_block, {}, cond ) || !_leaves;
        if ( evaluation_failed )
            return {};

        return _result;
    }
};

} // namespace

const BoolTailAnalysis::Shape *BoolTailAnalysis::find( ProgramLocation loc )
{
    const auto &blocks = _program.function( loc.func ).basic_blocks();
    ASSERT( loc.block < blocks.size(), "block id is out of bounds" );
    const auto &instructions = blocks[ loc.block ].instructions();
    ASSERT( loc.instr < instructions.size(), "instruction id is out of bounds" );

    const bool last_instruction = loc.instr + 1 == instructions.size();
    if ( !last_instruction )
        return nullptr;

    auto &function = _cache.at( loc.func );
    if ( function.empty() )
        function.resize( blocks.size() );

    auto &entry = function[ loc.block ];
    if ( !entry.analyzed )
    {
        entry.shape = recognize( loc );
        entry.analyzed = true;
    }

    return entry.shape ? &*entry.shape : nullptr;
}

opt< u32 > BoolTailAnalysis::local_byte( u32 function, const Instr &load ) const
{
    const auto &locals = _program.locals( function );
    const fold::Checks checks( _program, function );

    const bool invalid_load = !fold::matches( load, Opcode::LOAD,
            Modifier::NONE, { Descriptor::LOCAL, Descriptor::LOCAL } )
        || !checks.scalar_local( load.operands()[ 0 ] );
    if ( invalid_load )
        return {};

    const auto num_bytes = [ & ]( u32 operand )
        { return locals[ load.operands()[ operand ] ].num_bytes(); };
    const bool invalid_widths = num_bytes( 0 ) != 1
        || num_bytes( 1 ) != _program.num_cpu_bits() / 8;
    if ( invalid_widths )
        return {};

    return checks.addressed_local( load.operands()[ 1 ], 1 );
}

opt< BoolTailAnalysis::Shape > BoolTailAnalysis::recognize(
    ProgramLocation loc ) const
{
    const auto &blocks = _program.function( loc.func ).basic_blocks();
    const auto &root = blocks[ loc.block ];
    const fold::Checks checks( _program, loc.func );
    if ( root.instructions().back().opcode() != Opcode::BRANCH )
        return {};

    ASSERT( root.successors().size() == 2, "BRANCH must have two successors" );

    const auto join = boolean_join( _program, loc );
    if ( !join )
        return {};

    Shape shape{};
    shape.join = join->first;
    shape.destination = join->second;

    std::vector< u8 > color( blocks.size() );
    std::vector< u64 > cost( blocks.size() );
    std::set< u32 > writes;
    u32 instructions = 0;

    std::function< bool( u32 ) > visit = [ & ]( u32 b )
    {
        ASSERT( b < blocks.size(), "block id is out of bounds" );
        if ( b == shape.join )
            return true;

        if ( b == loc.block || color[ b ] == 1 )
            return false;

        if ( color[ b ] == 2 )
            return true;

        color[ b ] = 1;
        shape.blocks.push_back( b );
        const auto &bb = blocks[ b ];
        const auto &is = bb.instructions();
        ASSERT( !is.empty(), "basic block must have a terminator" );

        if ( shape.blocks.size() > 24 )
            return false;

        instructions += is.size();
        if ( instructions > 128 )
            return false;

        for ( u64 k = 0; k + 1 < is.size(); ++k )
        {
            const auto written = boolean_write( _program, *this, loc.func, is[ k ] );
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

        return true;
    };

    for ( const auto b : root.successors() )
    {
        if ( !visit( b ) )
            return {};

        shape.cost = std::max( shape.cost, cost[ b ] );
    }

    shape.writes.assign( writes.begin(), writes.end() );
    return shape;
}

bool Executor::fold_bool_tail( State &state, const eval::Branch &branch ) try
{
    const auto loc = state.frame().loc;
    const auto *shape = _bool_tails.find( loc );

    const bool cannot_fold = !shape || branch.condition.is_true()
        || branch.condition.is_false()
        || state.depth > std::numeric_limits< u64 >::max() - shape->cost;
    if ( cannot_fold )
        return false;

    const auto &root = _program.block( loc );
    ASSERT( root.successors()[ 0 ] == branch.false_block, "false branch target mismatch" );
    ASSERT( root.successors()[ 1 ] == branch.true_block, "true branch target mismatch" );

    fold::Memory scratch( _program, state, _memory, _ctx );
    BooleanEvaluation evaluation( _program, _bool_tails, *shape, state, _ctx, scratch );

    const auto result = evaluation.evaluate( branch );
    if ( !result || !scratch.can_omit_writes( shape->writes ) )
        return false;

    const auto &local_address = state.frame().local_address( shape->destination );
    auto memory = _memory.probe_store( state, local_address, 1, *result );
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
