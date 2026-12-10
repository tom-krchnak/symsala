#include "exec/branch/fold_checks.hpp"


namespace sala::sym::exec::fold
{

bool valid_resize( Opcode opcode, Modifier modifier, u64 destination, u64 source )
{
    if ( !destination || destination > 8 || !source || source > 8 )
        return false;

    switch ( opcode )
    {
        case Opcode::COPY:
            return modifier == Modifier::NONE && destination == source;
        case Opcode::EXTEND:
            return integer_modifier( modifier ) && destination > source;
        case Opcode::TRUNCATE:
            return integer_modifier( modifier ) && destination < source;
        default:
            return false;
    }
}

bool Checks::scalar_local( u32 local ) const
{
    const auto &locals = _program.locals( _function );
    ASSERT( local < locals.size(), "local id is out of bounds" );
    return locals[ local ].num_bytes() > 0 && locals[ local ].num_bytes() <= 8;
}

bool Checks::scalar_operand( const Instr &instr, u32 operand ) const
{
    ASSERT( operand < instr.operands().size(), "operand index is out of bounds" );
    ASSERT( instr.operands().size() == instr.descriptors().size(),
        "operand and descriptor counts must match" );

    const auto id = instr.operands()[ operand ];
    switch ( instr.descriptors()[ operand ] )
    {
        case Descriptor::LOCAL:
            return scalar_local( id );
        case Descriptor::PARAMETER:
        {
            const auto &params = _program.params( _function );
            ASSERT( id < params.size(), "parameter id is out of bounds" );

            return params[ id ].num_bytes() > 0
                && params[ id ].num_bytes() <= 8;
        }
        case Descriptor::CONSTANT:
        {
            const auto &constants = _program.constants();
            ASSERT( id < constants.size(), "constant id is out of bounds" );

            return !constants[ id ].bytes().empty()
                && constants[ id ].bytes().size() <= 8;
        }
        default:
            return false;
    }
}

opt< u32 > Checks::addressed_local( u32 pointer, u64 max_bytes ) const
{
    const auto &locals = _program.locals( _function );
    opt< u32 > object;
    u32 definitions = 0;

    for ( const auto &block : _program.function( _function ).basic_blocks() )
    {
        for ( const auto &instr : block.instructions() )
        {
            const bool not_definition = instr.opcode() == Opcode::STORE
                || instr.opcode() == Opcode::BRANCH
                || instr.opcode() == Opcode::JUMP
                || instr.opcode() == Opcode::RET;
            if ( not_definition )
                continue;

            const bool different_destination = instr.operands().empty()
                || instr.descriptors()[ 0 ] != Descriptor::LOCAL
                || instr.operands()[ 0 ] != pointer;
            if ( different_destination )
                continue;

            ++definitions;
            const bool local_address = matches( instr, Opcode::ADDRESS,
                Modifier::NONE, { Descriptor::LOCAL, Descriptor::LOCAL } );
            if ( local_address )
            {
                ASSERT( instr.operands()[ 1 ] < locals.size(),
                    "local id is out of bounds" );
                const auto bytes = locals[ instr.operands()[ 1 ] ].num_bytes();
                if ( bytes > 0 && bytes <= max_bytes )
                    object = instr.operands()[ 1 ];
            }
        }
    }

    return definitions == 1 ? object : opt< u32 >{};
}

opt< u32 > Checks::returned_byte( const sala::BasicBlock &block ) const
{
    const auto &instructions = block.instructions();
    const bool invalid_return = instructions.size() < 2
        || instructions.back().opcode() != Opcode::RET;
    if ( invalid_return )
        return {};

    ASSERT( block.successors().empty(), "RET must not have successors" );
    ASSERT( has_arity( instructions.back(), 0 ), "RET must not have operands" );

    const auto &store = instructions[ instructions.size() - 2 ];
    const bool invalid_store = !matches( store, Opcode::STORE, Modifier::NONE,
            { Descriptor::PARAMETER, Descriptor::LOCAL } )
        || store.operands()[ 0 ] != 0 || !scalar_local( store.operands()[ 1 ] );
    if ( invalid_store )
        return {};

    const auto &locals = _program.locals( _function );
    auto value = store.operands()[ 1 ];
    for ( u64 k = instructions.size() - 2; k > 0; --k )
    {
        const auto &instr = instructions[ k - 1 ];
        const bool invalid_resize = !has_descriptors( instr,
                { Descriptor::LOCAL, Descriptor::LOCAL } )
            || instr.operands()[ 0 ] != value
            || !scalar_local( instr.operands()[ 1 ] )
            || !valid_resize( instr.opcode(), instr.modifier(),
                locals[ value ].num_bytes(),
                locals[ instr.operands()[ 1 ] ].num_bytes() );
        if ( invalid_resize )
            return {};

        value = instr.operands()[ 1 ];
    }

    return locals[ value ].num_bytes() == 1
        ? opt< u32 >{ value }
        : opt< u32 >{};
}

bool Checks::terminator( const sala::BasicBlock &block ) const
{
    ASSERT( !block.instructions().empty(), "basic block must have a terminator" );

    const auto &end = block.instructions().back();
    if ( end.opcode() == Opcode::JUMP )
    {
        ASSERT( block.successors().size() == 1, "JUMP must have one successor" );
        ASSERT( has_arity( end, 0 ), "JUMP must not have operands" );

        return true;
    }

    if ( end.opcode() != Opcode::BRANCH )
        return false;

    ASSERT( block.successors().size() == 2, "BRANCH must have two successors" );

    return has_descriptors( end, { Descriptor::LOCAL } )
        && scalar_local( end.operands()[ 0 ] )
        && _program.locals( _function )[ end.operands()[ 0 ] ].num_bytes() == 1;
}

} // namespace sala::sym::exec::fold
