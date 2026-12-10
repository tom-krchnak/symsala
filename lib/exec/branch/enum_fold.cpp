#include "exec/branch/enum_fold.hpp"
#include "exec/branch/fold_checks.hpp"
#include "exec/branch/fold_memory.hpp"
#include "exec/exec.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <string>

namespace sala::sym::exec
{
namespace
{

class EnumerationRecognition
{
    const Program &_program;
    u32 _function;

    fold::Checks _checks;
    EnumFoldAnalysis::Shape _shape{};
    std::set< u32 > _used, _roots, _skipped;
    std::set< std::string > _first_loads;
    std::string _first_recipe;
    u32 _atoms = 0;

    bool constant( u32 c, u64 n, u64 value ) const
    {
        ASSERT( c < _program.constants().size(), "constant id is out of bounds" );
        const auto &bytes = _program.constants()[ c ].bytes();
        if ( bytes.size() != n )
            return false;

        for ( u32 i = 0; i < bytes.size(); ++i )
        {
            if ( bytes[ i ] != ( ( value >> ( 8 * i ) ) & 255 ) )
                return false;
        }

        return true;
    }

    bool match_tail( u32 b, bool last, u32 cmp )
    {
        const auto &blocks = _program.function( _function ).basic_blocks();
        const auto &locals = _program.locals( _function );
        ASSERT( b < blocks.size(), "block id is out of bounds" );

        const auto &bb = blocks[ b ];
        const auto &is = bb.instructions();
        const bool invalid_tail = is.size() != 2
            || !fold::matches( is[ 0 ], Opcode::COPY, Modifier::NONE,
                { Descriptor::LOCAL, last ? Descriptor::LOCAL : Descriptor::CONSTANT } )
            || !_checks.scalar_local( is[ 0 ].operands()[ 0 ] )
            || locals[ is[ 0 ].operands()[ 0 ] ].num_bytes() != 1
            || is[ 1 ].opcode() != Opcode::JUMP;
        if ( invalid_tail )
            return false;

        ASSERT( bb.successors().size() == 1, "JUMP must have one successor" );
        const auto destination = is[ 0 ].operands()[ 0 ], join = bb.successors()[ 0 ];

        if ( _atoms == 0 && !last )
        {
            _shape.destination = destination;
            _shape.join = join;
        }
        else if ( _shape.destination != destination || _shape.join != join )
            return false;

        if ( last )
        {
            if ( is[ 0 ].operands()[ 1 ] != cmp )
                return false;
        }
        else if ( !constant( is[ 0 ].operands()[ 1 ], 1, 1 ) )
            return false;

        _used.insert( b );
        _skipped.insert( destination );

        return true;
    }

    opt< std::string > read_recipe( const sala::BasicBlock &block, u32 l,
        u64 before, u32 depth, std::set< std::string > &loads, std::set< u32 > &roots )
    {
        const auto &is = block.instructions();
        const auto &locals = _program.locals( _function );
        if ( !_checks.scalar_local( l ) || depth > 12 )
            return {};

        const Instr *def = nullptr;
        u64 at = 0;
        for ( u64 k = before; k > 0; --k )
        {
            const auto &v = is[ k - 1 ];
            const bool defines_local = !v.operands().empty()
                && v.descriptors()[ 0 ] == Descriptor::LOCAL
                && v.operands()[ 0 ] == l
                && v.opcode() != Opcode::STORE;
            if ( defines_local )
            {
                def = &v;
                at = k - 1;
                break;
            }
        }

        if ( !def || def->opcode() == Opcode::ADDRESS )
        {
            roots.insert( l );
            return "input:" + std::to_string( l );
        }

        if ( !fold::has_descriptors( *def, { Descriptor::LOCAL, Descriptor::LOCAL } ) )
            return {};

        const auto arg = def->operands()[ 1 ];
        const auto child = read_recipe( block, arg, at, depth + 1, loads, roots );
        if ( !child )
            return {};

        const auto width = locals[ l ].num_bytes();
        const bool matching_copy = def->opcode() == Opcode::COPY
            && def->modifier() == Modifier::NONE
            && width == locals[ arg ].num_bytes();
        if ( matching_copy )
            return child;

        const bool matching_load = def->opcode() == Opcode::LOAD
            && def->modifier() == Modifier::NONE
            && locals[ arg ].num_bytes() == _program.num_cpu_bits() / 8;
        if ( matching_load )
        {
            const auto key = "load" + std::to_string( width ) + "(" + *child + ")";
            loads.insert( key );
            if ( _atoms == 0 )
                _shape.reads.push_back( { arg, width, u32( at ) } );

            return key;
        }

        const bool matching_resize = ( def->opcode() == Opcode::EXTEND
                || def->opcode() == Opcode::TRUNCATE )
            && fold::valid_resize( def->opcode(), def->modifier(), width,
                locals[ arg ].num_bytes() );
        if ( matching_resize )
        {
            return std::to_string( u32( def->opcode() ) ) + ":" +
                   std::to_string( u32( def->modifier() ) ) + ":" +
                   std::to_string( width ) + "(" + *child + ")";
        }

        return {};
    }

    bool record_first_reads( const sala::BasicBlock &block )
    {
        const auto &is = block.instructions();

        const auto instr_cmp = []( const auto &a, const auto &b )
            { return a.instruction < b.instruction; };
        const auto first_read = std::min_element( _shape.reads.begin(),
            _shape.reads.end(), instr_cmp )->instruction;

        for ( const auto &r : _shape.reads )
        {
            for ( u64 k = r.instruction + 1; k + 1 < is.size(); ++k )
            {
                const auto &v = is[ k ];
                const bool overwrites_pointer = !v.operands().empty()
                    && v.descriptors()[ 0 ] == Descriptor::LOCAL
                    && v.operands()[ 0 ] == r.pointer
                    && v.opcode() != Opcode::STORE;
                if ( overwrites_pointer )
                    return false;
            }
        }

        for ( u64 k = first_read; k + 1 < is.size(); ++k )
        {
            const auto &v = is[ k ];
            const bool unsupported_opcode = v.opcode() != Opcode::LOAD
                && v.opcode() != Opcode::COPY && v.opcode() != Opcode::EXTEND
                && v.opcode() != Opcode::TRUNCATE && v.opcode() != Opcode::EQUAL;
            if ( unsupported_opcode )
                return false;

            const bool invalid_destination = v.descriptors()[ 0 ] != Descriptor::LOCAL
                || !_checks.scalar_local( v.operands()[ 0 ] );
            if ( invalid_destination )
                return false;

            _skipped.insert( v.operands()[ 0 ] );
        }

        return true;
    }

    bool match_repeated_reads( const sala::BasicBlock &block )
    {
        const auto &is = block.instructions();
        const auto &locals = _program.locals( _function );

        std::set< u32 > defined = _roots;
        for ( u64 k = 0; k + 1 < is.size(); ++k )
        {
            const auto &v = is[ k ];
            const auto op = v.opcode();
            const bool unsupported_opcode = op != Opcode::LOAD
                && op != Opcode::COPY && op != Opcode::EXTEND
                && op != Opcode::TRUNCATE && op != Opcode::EQUAL;
            if ( unsupported_opcode )
                return false;

            const bool invalid_destination = v.descriptors()[ 0 ] != Descriptor::LOCAL
                || !_checks.scalar_local( v.operands()[ 0 ] );
            if ( invalid_destination )
                return false;

            for ( u32 j = 1; j < v.operands().size(); ++j )
            {
                if ( v.descriptors()[ j ] == Descriptor::LOCAL )
                {
                    if ( !defined.contains( v.operands()[ j ] ) )
                        return false;
                }
                else
                {
                    if ( v.descriptors()[ j ] != Descriptor::CONSTANT )
                        return false;

                    ASSERT( v.operands()[ j ] < _program.constants().size(),
                        "constant id is out of bounds" );
                }
            }

            if ( op == Opcode::EQUAL && &v != &is[ is.size() - 2 ] )
                return false;

            if ( op == Opcode::LOAD )
            {
                std::set< std::string > loads;
                std::set< u32 > roots;
                const auto key = read_recipe( block, v.operands()[ 0 ],
                    k + 1, 0, loads, roots );

                if ( !key || !_first_loads.contains( *key ) )
                    return false;
            }
            else if ( op != Opcode::EQUAL )
            {
                if ( v.descriptors()[ 1 ] != Descriptor::LOCAL )
                    return false;

                const auto a = locals[ v.operands()[ 0 ] ].num_bytes();
                const auto b = locals[ v.operands()[ 1 ] ].num_bytes();
                if ( !fold::valid_resize( op, v.modifier(), a, b ) )
                    return false;
            }

            const auto dest = v.operands()[ 0 ];
            if ( _roots.contains( dest ) || dest == _shape.source )
                return false;

            _skipped.insert( dest );
            defined.insert( dest );
        }

        _shape.cost += is.size();
        return true;
    }

    bool match_atom( u32 block, bool &last, u32 &next )
    {
        const auto &blocks = _program.function( _function ).basic_blocks();
        const auto &locals = _program.locals( _function );

        ASSERT( block < blocks.size(), "block id is out of bounds" );
        if ( _used.contains( block ) )
            return false;

        _used.insert( block );
        const auto &bb = blocks[ block ];
        const auto &is = bb.instructions();
        if ( is.size() < 3 )
            return false;

        last = is.back().opcode() == Opcode::JUMP;
        if ( !last && is.back().opcode() != Opcode::BRANCH )
            return false;

        const auto &cmp = is[ is.size() - 2 ];
        const bool matching_comparison = fold::matches( cmp, Opcode::EQUAL, Modifier::UNSIGNED,
            { Descriptor::LOCAL, Descriptor::LOCAL, Descriptor::CONSTANT } );
        if ( !matching_comparison )
            return false;

        const auto result = cmp.operands()[ 0 ];
        const auto source = cmp.operands()[ 1 ];
        const auto c = cmp.operands()[ 2 ];

        const bool invalid_comparison = !_checks.scalar_local( result )
            || !_checks.scalar_local( source ) || locals[ result ].num_bytes() != 1
            || _program.constants()[ c ].bytes().size() != locals[ source ].num_bytes();
        if ( invalid_comparison )
            return false;

        if ( last )
        {
            ASSERT( bb.successors().size() == 1, "JUMP must have one successor" );
            if ( !match_tail( bb.successors()[ 0 ], true, result ) )
                return false;
        }
        else
        {
            ASSERT( bb.successors().size() == 2, "BRANCH must have two successors" );
            const bool invalid_branch = !fold::has_descriptors( is.back(), { Descriptor::LOCAL } )
                || is.back().operands()[ 0 ] != result
                || !match_tail( bb.successors()[ 1 ], false, result );
            if ( invalid_branch )
                return false;
        }

        std::set< std::string > loads;
        std::set< u32 > roots;
        const auto expression = read_recipe( bb, source,
            is.size() - 2, 0, loads, roots );

        if ( !expression || loads.empty() )
            return false;

        if ( _atoms == 0 )
        {
            _first_recipe = *expression;
            _first_loads = loads;
            _roots = roots;
            _shape.source = source;
            if ( !record_first_reads( bb ) )
                return false;
        }
        else if ( *expression != _first_recipe || loads != _first_loads || roots != _roots )
            return false;

        _shape.constants.push_back( c );
        if ( _atoms > 0 && !match_repeated_reads( bb ) )
            return false;

        if ( !last )
            next = bb.successors()[ 0 ];

        return true;
    }

  public:

    EnumerationRecognition( const Program &program, u32 function )
        : _program( program )
        , _function( function )
        , _checks( program, function )
    {}

    opt< EnumFoldAnalysis::Shape > recognize()
    {
        const auto &blocks = _program.function( _function ).basic_blocks();
        if ( blocks.size() < 5 || blocks.size() > 40 )
            return {};

        u32 block = 0;
        bool finished = false;
        for ( ; _atoms < 8; ++_atoms )
        {
            bool last = false;
            if ( !match_atom( block, last, block ) )
                return {};

            if ( last )
            {
                finished = true;
                ++_atoms;
                break;
            }
        }

        if ( !finished || _atoms < 2 || _used.contains( _shape.join ) )
            return {};

        ASSERT( _shape.join < blocks.size(), "jump target is out of bounds" );
        if ( _checks.returned_byte( blocks[ _shape.join ] ) != _shape.destination )
            return {};

        _used.insert( _shape.join );
        if ( _used.size() != blocks.size() )
            return {};

        _shape.cost += 2;
        _shape.skipped.assign( _skipped.begin(), _skipped.end() );

        return _shape;
    }
};

bool record_repeated_reads( const Program &program, const State &state,
    MemoryAccess &memory, const EnumFoldAnalysis::Shape &shape,
    fold::Memory &scratch )
{
    for ( const auto &r : shape.reads )
    {
        const auto p = memory.probe_load( state, state.frame()
            .local_address( r.pointer ), program.num_cpu_bits() / 8 );
        if ( !p || !scratch.record_read( *p, r.bytes ) )
            return false;
    }

    return true;
}

opt< Expr > enumeration_result( const Program &program, const State &state,
    MemoryAccess &memory, Expr::Context &ctx, const EnumFoldAnalysis::Shape &shape )
{
    const auto &locals = program.locals( state.frame().loc.func );
    const auto bytes = locals[ shape.source ].num_bytes();
    const auto source = memory.probe_load( state, state.frame()
        .local_address( shape.source ), bytes );
    if ( !source )
        return {};

    auto predicate = ctx.FALSE;
    for ( const auto c : shape.constants )
    {
        const auto value = memory.probe_load( state, state.constants.at( c ), bytes );
        if ( !value )
            return {};

        predicate = predicate || ( *source == *value );
    }

    return ite( predicate, ctx.bv_one( 8 ), ctx.bv_zero( 8 ) ).simplify();
}

} // namespace

opt< EnumFoldAnalysis::Shape > EnumFoldAnalysis::find( ProgramLocation loc )
{
    const auto &blocks = program.function( loc.func ).basic_blocks();
    ASSERT( loc.block < blocks.size(), "block id is out of bounds" );
    ASSERT( loc.instr < blocks[ loc.block ].instructions().size(),
        "instruction id is out of bounds" );
    if ( loc.block != 0 || loc.instr + 1 != blocks[ 0 ].instructions().size() )
        return {};

    auto &entry = cache.at( loc.func );
    if ( !entry.analyzed )
    {
        entry.shape = recognize( loc.func );
        entry.analyzed = true;
    }

    return entry.shape;
}

opt< EnumFoldAnalysis::Shape > EnumFoldAnalysis::recognize( u32 function ) const
{
    return EnumerationRecognition( program, function ).recognize();
}

bool Executor::fold_enumeration( State &state, const eval::Branch &branch ) try
{
    const auto loc = state.frame().loc;
    const auto shape = _enum_folds.find( loc );
    const bool cannot_fold = !shape || branch.condition.is_true()
        || branch.condition.is_false()
        || state.depth > std::numeric_limits< u64 >::max() - shape->cost;
    if ( cannot_fold )
        return false;

    const auto &bb = _program.block( loc );
    ASSERT( branch.false_block == bb.successors()[ 0 ], "false branch target mismatch" );
    ASSERT( branch.true_block == bb.successors()[ 1 ], "true branch target mismatch" );

    fold::Memory scratch( _program, state, _memory, _ctx );
    const bool unsafe_memory = !record_repeated_reads( _program, state,
        _memory, *shape, scratch ) || !scratch.can_omit_writes( shape->skipped );
    if ( unsafe_memory )
        return false;

    const auto result = enumeration_result( _program, state, _memory, _ctx, *shape );
    if ( !result )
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
