#include "search/finite/machine.hpp"
#include "core/external_symbol.hpp"

#include <algorithm>

namespace sala::sym::finite::detail
{

static bool supported_input_type( InputType type )
{
    switch ( type )
    {
        case InputType::Int:
        case InputType::UInt:
        case InputType::Char:
        case InputType::UChar:
        case InputType::Short:
        case InputType::UShort:
            return true;
        default:
            return false;
    }
}

Machine::Machine( const Program &program, const std::string &target, ProbeResult &out )
    : p( program ), result( out )
{
    validate_program();
    build_layout( target );
    build_code();
}

void Machine::validate_program() const
{
    require( p.functions().size() <= Limits::max_functions );
    require( p.entry_index() < p.functions().size() );
    require( p.entry_index() != p.initial_index() );

    require( p.entry().parameters().size() <= 1 );
    require( p.entry().local_variables().size() <= Limits::max_entry_locals );
    require( p.entry().name() == "main" );
    require( !p.entry().is_external() );

    require( !p.initializer().is_external() );
    require( p.initializer().parameters().empty() );
    require( p.initializer().local_variables().empty() );

    require( p.num_cpu_bits() == 32 || p.num_cpu_bits() == 64 );
    if ( !p.entry().parameters().empty() )
        require( p.entry().parameters()[ 0 ].num_bytes() == p.num_cpu_bits() / 8 );

    require( p.constants().size() <= max_constant_entries );
    require( p.statics().size() <= Limits::max_statics );
}

void Machine::build_layout( const std::string &target )
{
    for ( const auto &c : p.constants() )
    {
        require( c.num_bytes() != 0 );
        require( c.num_bytes() <= Limits::max_constant_bytes );

        u64 v = 0;
        if ( c.num_bytes() <= 4 )
        {
            for ( size_t i = 0; i < c.num_bytes(); ++i )
                v |= u64{ c.bytes()[ i ] } << ( 8 * i );
        }
        else
            v = undefined;

        values.push_back( v );
        bytes.push_back( c.num_bytes() );
    }

    constants = values.size();
    auto slot = [ & ]( const sala::Variable &var )
    {
        const auto n = var.num_bytes();
        require( !var.is_external() );
        require( n == 1 || n == 2 || n == 4 || n == 8 );
        bytes.push_back( n );
    };

    for ( const auto &s : p.statics() )
        slot( s );

    ret = bytes.size();
    bytes.push_back( 4 );
    functions.resize( p.functions().size() );

    for ( u32 j = 0; j < functions.size(); ++j )
    {
        const u32 f = j == 0 ? p.entry_index() : j == p.entry_index() ? 0 : j;
        const auto &fun = p.function( f );

        require( fun.name().size() <= Limits::max_function_name_bytes );
        require( fun.parameters().size() <= 4 );
        require( fun.local_variables().size() <= Limits::max_function_locals );
        require( bytes.size() + fun.parameters().size()
            + fun.local_variables().size() <= Limits::max_slots );

        functions[ f ].base = bytes.size();
        for ( const auto &s : fun.parameters() )
            slot( s );

        for ( const auto &s : fun.local_variables() )
            slot( s );

        functions[ f ].end = bytes.size();
        if ( f == p.entry_index() )
            boundary_end = bytes.size();

        classify_function( f, target );
    }

    require( input_fn != absent );
    require( target_fn != absent );
    values.resize( bytes.size(), undefined );
}

void Machine::classify_function( u32 f, const std::string &target )
{
    const auto &fun = p.function( f );

    if ( fun.name() == target )
    {
        require( target_fn == absent );
        target_fn = f;
    }
    else if ( fun.is_external() )
    {
        const auto symbol = describe_external( fun.name() );
        using Kind = ExternalSymbol::Kind;
        if ( const auto input = symbol.input_type )
        {
            require( supported_input_type( *input ) );
            require( input_fn == absent );
            require( fun.parameters().size() == 1 );
            require( fun.parameters()[ 0 ].num_bytes() == p.num_cpu_bits() / 8 );
            type = *input;
            input_fn = f;
        }
        else if ( symbol.kind == Kind::Abort )
            require( fun.parameters().empty() );
        else if ( symbol.kind == Kind::Exit )
        {
            require( fun.parameters().size() == 1 );
            require( fun.parameters()[ 0 ].num_bytes() == 4 );
        }
        else
        {
            const auto ptr = p.num_cpu_bits() / 8;
            require( symbol.kind == Kind::AssertFail );
            require( fun.parameters().size() == 4 );

            for ( u32 j = 0; j < 4; ++j )
            {
                const auto bytes = j == 2 ? 4 : ptr;
                require( fun.parameters()[ j ].num_bytes() == bytes );
            }
        }
    }
}

void Machine::build_code()
{
    u32 total = 0;
    for ( u32 f = 0; f < functions.size(); ++f )
    {
        if ( p.function( f ).is_external() )
            continue;

        const auto &blocks = p.function( f ).basic_blocks();
        require( !blocks.empty() );
        require( blocks.size() <= Limits::max_blocks_per_function );

        for ( const auto &block : blocks )
        {
            functions[ f ].blocks.push_back( total );
            require( !block.instructions().empty() );
            require( block.instructions().size()
                <= Limits::max_decoded_instructions - total );
            total += block.instructions().size();
        }
    }

    code.reserve( total );
    for ( u32 f = 0; f < functions.size(); ++f )
    {
        if ( p.function( f ).is_external() )
            continue;

        for ( const auto &block : p.function( f ).basic_blocks() )
        {
            for ( const auto &i : block.instructions() )
            {
                if ( !( code.size() % Limits::clock_check_interval ) )
                    require( Clock::now() < deadline );

                decode( f, block, i, &i == &block.instructions().back() );
            }
        }
    }

    require( site != absent );
}

void Machine::decode( u32 f, const sala::BasicBlock &block, const Instr &i, bool last )
{
    const auto op = i.opcode();
    const auto n = i.operands().size();

    require( n == i.descriptors().size() );
    require( n <= 5 );

    Step s{ op, i.modifier() == Modifier::SIGNED, static_cast< u8 >( n ) };
    for ( u32 j = 0; j < n; ++j )
    {
        const auto k = i.operands()[ j ];
        switch ( i.descriptors()[ j ] )
        {
            case Descriptor::FUNCTION:
                require( op == Opcode::CALL );
                require( j == 0 );
                require( k < functions.size() );
                s.arg[ j ] = k;
                break;
            case Descriptor::CONSTANT:
                require( k < constants );
                s.arg[ j ] = k;
                break;
            case Descriptor::STATIC:
                require( k < p.statics().size() );
                s.arg[ j ] = constants + k;
                break;
            case Descriptor::PARAMETER:
                require( k < p.params( f ).size() );
                s.arg[ j ] = functions[ f ].base + k;
                break;
            case Descriptor::LOCAL:
                require( k < p.locals( f ).size() );
                s.arg[ j ] = functions[ f ].base + p.params( f ).size() + k;
                break;
            default:
                throw Decline{};
        }
    }

    const auto [ a, b, c, d, e ] = s.arg;
    bool binary = false, terminator = false, writes = false;
    u32 successors = 0;

    switch ( op )
    {
        case Opcode::RET:
        case Opcode::HALT:
            require( !n );
            terminator = true;
            break;
        case Opcode::JUMP:
            require( !n );
            successors = 1;
            terminator = true;
            break;
        case Opcode::BRANCH:
            require( n == 1 );
            require( bytes[ a ] == 1 );
            successors = 2;
            terminator = true;
            break;
        case Opcode::ADDRESS:
            require( n == 2 );
            require( bytes[ a ] == p.num_cpu_bits() / 8 );
            require( b <= ret || a >= functions[ f ].base );
            writes = true;
            break;
        case Opcode::COPY:
            require( n == 2 );
            require( bytes[ a ] == bytes[ b ] );
            writes = true;
            break;
        case Opcode::STORE:
            require( n == 2 );
            require( bytes[ a ] == p.num_cpu_bits() / 8 );
            break;
        case Opcode::LOAD:
            require( n == 2 );
            require( bytes[ b ] == p.num_cpu_bits() / 8 );
            writes = true;
            break;
        case Opcode::CALL:
        {
            require( n != 0 );
            require( i.descriptors()[ 0 ] == Descriptor::FUNCTION );
            require( a != p.initial_index() );
            require( a != p.entry_index() );
            require( p.params( a ).size() == n - 1 );

            for ( u32 j = 1; j < n; ++j )
                require( bytes[ s.arg[ j ] ] == p.params( a )[ j - 1 ].num_bytes() );

            if ( a == input_fn )
            {
                require( site == absent );
                require( f == p.entry_index() );
                site = code.size();
            }
            break;
        }
        case Opcode::EQUAL:
        case Opcode::UNEQUAL:
        case Opcode::LESS:
        case Opcode::LESS_EQUAL:
        case Opcode::GREATER:
        case Opcode::GREATER_EQUAL:
            require( n == 3 );
            require( bytes[ a ] == 1 );
            binary = writes = true;
            break;
        case Opcode::ADD:
        case Opcode::SUB:
        case Opcode::MUL:
        case Opcode::DIV:
        case Opcode::REM:
            require( n == 3 );
            require( bytes[ a ] == bytes[ b ] );
            binary = writes = true;
            break;
        default:
            throw Decline{};
    }

    const bool writes_constant = writes && a < constants;
    if ( writes_constant )
    {
        require( f == p.initial_index() );
        require( op == Opcode::ADDRESS );
    }

    if ( binary )
    {
        require( s.sign || i.modifier() == Modifier::UNSIGNED );
        require( bytes[ b ] == bytes[ c ] );
        require( bytes[ b ] == 1 || bytes[ b ] == 2 || bytes[ b ] == 4 );
    }
    else
        require( i.modifier() == Modifier::NONE );

    require( last == terminator );

    if ( last )
    {
        const auto &edges = block.successors();
        require( edges.size() == successors );

        for ( u32 edge : edges )
            require( edge < functions[ f ].blocks.size() );

        if ( successors )
            s.no = functions[ f ].blocks[ edges[ 0 ] ];
        if ( successors == 2 )
            s.yes = functions[ f ].blocks[ edges[ 1 ] ];
    }

    code.push_back( s );
}

} // namespace sala::sym::finite::detail
