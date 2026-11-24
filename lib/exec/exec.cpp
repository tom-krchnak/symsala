#include "exec/exec.hpp"
#include "exec/branch.hpp"

#include "search/search.hpp"
#include "smt/error.hpp"


namespace sala::sym::exec
{

Executor::Executor( const Program &program, const ExecConfig &config )
    : _program( program )
    , _config( config )
    , _smt( _config.solver.provider )
    , _ctx( _smt.terms() )
    , _queries( _smt.solvers() )
    , _memory( program, _config, _ctx )
    , _eval( program, _memory )
{}

RunResult Executor::run()
{
    reset();
    init();

    execute();

    return result( _states );
}

RunResult result( const StateManager &states )
{
    for ( const auto &state : states.states() )
    {
        if ( state->status == State::Status::Running
                || state->status == State::Status::Incomplete )
            return RunResult::Incomplete;
    }

    return RunResult::Exhausted;
}

void Executor::fail( State &state, Terminal::Error error, Expr guard )
{
    ASSERT( state.status == State::Status::Running, "state is already terminal" );
    ASSERT( guard.valid() && guard.is_bool() && &guard.ctx() == &_ctx,
        "invalid terminal guard" );

    const auto location = state.frames.empty()
        ? opt< ProgramLocation >{} : opt< ProgramLocation >{ state.frame().loc };
    const auto status = std::holds_alternative< mem::Incomplete >( error )
        ? State::Status::Incomplete : State::Status::Error;

    state.path_cond.add( guard );
    state.terminal = Terminal{ std::move( guard ), location, std::move( error ) };
    state.status = status;
    _search->update( state, {} );
}

template< typename Action >
void Executor::attempt( State &state, Action &&action )
{
    try
    {
        action();
    }
    catch ( const MemoryFailure &failure )
    {
        std::visit( [ & ]( const auto &error )
            { fail( state, error, failure.guard ); }, failure.error );
    }
    catch ( const exc::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.bool_val( true ) );
    }
    catch ( const smt::Unsupported &error )
    {
        fail( state, mem::Unsupported( error.what() ), _ctx.bool_val( true ) );
    }
    catch ( const smt::BackendFailure &error )
    {
        fail( state, mem::SolverFailure( error.what() ), _ctx.bool_val( true ) );
    }
}


void Executor::init()
{
    _search = make_searcher( _config.search );
    init_program();
}

void Executor::reset()
{
    _search.reset();
    _states.reset();
}

void Executor::init_program()
{
    _program.entry();

    exec::State &initial = _states.create( _memory.initial() );
    attempt( initial, [ & ] { init_program( initial ); } );
}

void Executor::init_program( State &initial )
{
    for ( const auto &constant : _program.constants() )
    {
        const auto size = extent( constant.num_bytes() );
        const auto address = _memory.allocate( initial,
            mem::AllocRequest{ .size = size, .duration = mem::StorageDuration::Global } );

        initial.constants.push_back( address );

        for ( u64 i = 0; i < constant.num_bytes(); ++i )
        {
            const auto offset = _ctx.bv_val( i, _memory.layout().ptr_bits );
            _memory.store( initial, _ctx.make( Expr::Op::Add, address, offset ), 1,
                _ctx.bv_val( constant.bytes()[ i ], 8 ) );
        }
    }

    for ( const auto &variable : _program.statics() )
    {
        const auto size = extent( variable.num_bytes() );
        initial.statics.push_back( _memory.allocate( initial,
            mem::AllocRequest{ .size = size, .duration = mem::StorageDuration::Global } ) );
    }

    if ( _program.has_initializer() )
        enter( initial, _program.initial_index(), {}, initial.new_scope() );
    else
        enter_entry( initial );

    _search->start( initial );
}

Expr Executor::extent( u64 bytes ) const
{
    if ( bytes > _memory.layout().max() )
        throw UNSUPPORTED( "object size exceeds pointer width" );

    return _ctx.bv_val( bytes, _memory.layout().ptr_bits );
}

Expr Executor::allocate_stack( State &state, u64 bytes, mem::ScopeId scope )
{
    mem::AllocRequest request
    {
        .size = extent( bytes ),
        .duration = mem::StorageDuration::Stack,
        .scope = scope
    };

    return _memory.allocate( state, request );
}

std::vector< Expr > Executor::init_entry( State &state, mem::ScopeId scope )
{
    const auto &params = _program.entry().parameters();
    if ( params.empty() )
        return {};

    const auto ptr_bytes = _memory.layout().ptr_bits / 8;
    const bool return_buffer = params.size() == 1
        && params[ 0 ].num_bytes() == ptr_bytes;
    const bool main_abi = params.size() == 3
        && params[ 0 ].num_bytes() == ptr_bytes
        && params[ 1 ].num_bytes() == 4
        && params[ 2 ].num_bytes() == ptr_bytes;

    if ( !return_buffer && !main_abi )
        throw UNSUPPORTED( "entry function signature" );

    std::vector< Expr > args;
    args.push_back( allocate_stack( state, 4, scope ) );

    if ( main_abi )
    {
        const auto argv = allocate_stack( state, ptr_bytes, scope );
        _memory.store( state, argv, ptr_bytes,
            _ctx.bv_val( 0, _memory.layout().ptr_bits ) );

        args.push_back( _ctx.bv_val( 0, 32 ) );
        args.push_back( argv );
    }

    return args;
}

void Executor::enter_entry( State &state )
{
    const auto scope = state.new_scope();
    const auto args = init_entry( state, scope );

    enter( state, _program.entry_index(), args, scope );
}

void Executor::enter( State &state, u32 function_index,
    view< Expr > args, mem::ScopeId scope )
{
    const auto &function = _program.function( function_index );

    if ( function.is_external() )
        throw UNSUPPORTED( "external entry function" );

    if ( function.basic_blocks().empty() )
        throw ERROR( "function has no entry block" );

    if ( args.size() != function.parameters().size() )
        throw UNSUPPORTED( "function argument count" );

    Frame frame{ .loc = { .func = function_index }, .scope = scope };

    for ( const auto &param : function.parameters() )
        frame.params.push_back( allocate_stack( state, param.num_bytes(), frame.scope ) );

    for ( const auto &local : function.local_variables() )
        frame.locals.push_back( allocate_stack( state, local.num_bytes(), frame.scope ) );

    for ( u64 i = 0; i < args.size(); ++i )
    {
        _memory.store( state, frame.params[ i ],
            function.parameters()[ i ].num_bytes(), args[ i ] );
    }

    state.frames.push_back( std::move( frame ) );
}

void Executor::execute()
{
    while ( !_search->empty() )
    {
        State &state = _search->take();
        if ( state.status != State::Status::Running )
            continue;

        attempt( state, [ & ]
        {
            auto result = _eval.step( state );
            handle_result( state, std::move( result ) );
        } );
    }
}

void Executor::handle_result( State &state, eval::Result &&result )
{
    ASSERT( state.status == State::Status::Running, "cannot execute a terminal state" );

    auto step = [ &state, this ]( auto &&step )
    {
        handle( state, std::forward< decltype( step ) >( step ) );
    };

    std::visit( std::move( step ), std::move( result ) );
}

void Executor::handle( State &state, eval::Advance && )
{
    ASSERT( !state.frames.empty(), "cannot advance without a frame" );
    ++state.frame().loc.instr;

    State *successors[] = { &state };
    _search->update( state, successors );
}

void Executor::handle( State &state, eval::Return && )
{
    ASSERT( !state.frames.empty(), "cannot return without a frame" );

    const auto function_id = state.frame().loc.func;
    const bool from_initializer = _program.is_initializer( function_id );

    _memory.retire_frame( state );
    state.frames.pop_back();

    if ( !state.frames.empty() )
    {
        handle( state, eval::Advance{} );
        return;
    }

    if ( from_initializer )
    {
        enter_entry( state );
        State *successors[] = { &state };
        _search->update( state, successors );

        return;
    }

    state.status = State::Status::Completed;
    _search->update( state, {} );
}

void Executor::handle( State &state, eval::Halt && )
{
    fail( state, ProgramError{ "halt instruction" }, _ctx.bool_val( true ) );
}

void Executor::jump( State &state, u32 block )
{
    ASSERT( !state.frames.empty(), "cannot jump without a frame" );

    const auto &function = _program.function( state.frame().loc.func );
    auto block_count = function.basic_blocks().size();

    ASSERT( block < block_count, "jump target is out of bounds" );

    auto &loc = state.frame().loc;
    loc.block = block;
    loc.instr = 0;
}

void Executor::handle( State &state, eval::Jump &&target )
{
    jump( state, target.block );

    State *successors[] = { &state };
    _search->update( state, successors );
}

void Executor::handle( State &state, eval::Branch &&branch )
{
    BranchTransitions transitions( _states, _queries );
    const auto arms = transitions.apply( state, branch );
    if ( arms.empty() )
    {
        _search->update( state, {} );
        return;
    }

    std::vector< State * > successors;
    for ( const auto &arm : arms )
    {
        if ( arm.failure )
        {
            fail( *arm.state, *arm.failure, arm.guard );
            continue;
        }

        jump( *arm.state, arm.block );
        successors.push_back( arm.state );
    }

    if ( !successors.empty() )
        _search->update( state, successors );
}

void Executor::handle( State &, eval::Call && )
{
    throw UNSUPPORTED( "function calls" );
}

} // namespace sala::sym::exec
