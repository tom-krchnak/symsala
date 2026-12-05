#include "exec/exec.hpp"
#include "exec/branch/transitions.hpp"
#include "exec/external/replay.hpp"

#include "search/search.hpp"
#include "smt/error.hpp"

#include <algorithm>


namespace sala::sym::exec
{

Executor::Executor( Program program, const ExecConfig &config,
    StateManager::ReleaseObserver before_release )
    : _program( std::move( program ) )
    , _config( verify_config( config, _program ) )
    , _analysis( config.analysis )
    , _smt( _config.solver.provider )
    , _ctx( _smt.terms() )
    , _states( _stats.exec, std::move( before_release ) )
    , _queries( _smt.solvers(), _stats.solver )
    , _memory( _program, _config, _ctx, _states, _queries )
    , _eval( _program, _memory, _stats.eval )
{}

bool Executor::confirms( Program program, ExecConfig config, const ConcreteTestCase &test )
{
    config.output.enabled = config.output.generate_tests = false;
    config.trace = {};
    config.search.strategy = search::Strategy::DFS;
    config.fold_branches = false;
    ASSERT( config.analysis.cover_error_call() );

    Executor replay( std::move( program ), config );
    replay._forced = &test;
    const bool single_covered_state = replay.run() == RunResult::Covered
        && replay.num_states() == 1;
    if ( !single_covered_state )
        return false;

    const auto &events = replay.state( 0 ).inputs;
    if ( events.size() != test.inputs.size() )
        return false;

    for ( size_t i = 0; i < events.size(); ++i )
    {
        const auto &event = events[ i ];
        const auto &input = test.inputs[ i ];
        const bool event_matches = event.unsupported.empty() && event.type == input.type
            && event.width == input.width && event.value.numeral_u64() == input.low;
        if ( !event_matches )
            return false;
    }

    return true;
}

RunResult Executor::run()
{
    reset();

    verify_config( _config, _program );

    const auto finish_trace = [ & ]( std::string_view outcome,
        std::string_view reason = {} )
    {
        _states.observe( nullptr );
        _queries.observe( nullptr );
        if ( _trace )
            _trace->finish( outcome, _stats, reason );
    };

    try
    {
        if ( _config.trace.enabled() )
        {
            const auto target = _analysis.request().cover_error_call()
                ? _analysis.request().coverage().target : std::string_view{};
            _trace = make_ptr< trace::Recorder >( _config.trace, _program,
                search::to_string( _config.search.strategy ), target );

            _states.observe( _trace.get() );
            _queries.observe( _trace.get() );
        }

        if ( _config.output.enabled )
        {
            auto target = _analysis.request().cover_error_call()
                ? _analysis.request().coverage().target
                : "";

            _output = make_ptr< output::Session >( _config.output,
                _memory.layout().ptr_bits, target );
        }

        init();
        execute();
        _analysis.finish( result( _states ) );
        finish_trace( to_string( _analysis.result() ) );
    }
    catch ( const output::Failure &error )
    {
        if ( _analysis.generation().requested )
            _analysis.generation_failed( error.what() );

        _analysis.finish( AnalysisResult::Incomplete );
        finish_trace( "failed", error.what() );

        throw;
    }
    catch ( const std::exception &error )
    {
        _analysis.finish( AnalysisResult::Incomplete );
        finish_trace( "failed", error.what() );
        throw;
    }
    catch ( ... )
    {
        _analysis.finish( AnalysisResult::Incomplete );
        finish_trace( "failed", "non-standard exception" );
        throw;
    }

    return _analysis.result();
}

RunResult result( const StateManager &states )
{
    if constexpr ( Statistics::enabled )
    {
        const auto &stats = states.statistics();
        if ( stats.covered )
            return RunResult::Covered;

        if ( stats.running || stats.incomplete )
            return RunResult::Incomplete;
    }
    else
    {
        bool incomplete = false;
        for ( const auto &state : states.states() )
        {
            if ( state->status() == State::Status::Covered )
                return RunResult::Covered;

            incomplete |= state->status() == State::Status::Running
                || state->status() == State::Status::Incomplete;
        }

        if ( incomplete )
            return RunResult::Incomplete;
    }

    return RunResult::Exhausted;
}

void Executor::fail( State &state, Terminal::Error error, Expr guard )
{
    ASSERT( state.status() == State::Status::Running, "state is already terminal" );
    ASSERT( guard.valid() && guard.is_bool() && &guard.ctx() == &_ctx,
        "invalid terminal guard" );

    const auto location = state.frames.empty()
        ? opt< ProgramLocation >{} : opt< ProgramLocation >{ state.frame().loc };
    const auto status = error.is_incomplete()
        ? State::Status::Incomplete : State::Status::Error;

    state.path_cond.add( guard );
    state.terminal = Terminal{ std::move( guard ), location, std::move( error ) };
    _states.set_status( state, status );

    update_search( state, {} );
}


void Executor::init()
{
    const auto target = _analysis.request().cover_error_call()
        ? _analysis.request().coverage().target : "";

    _search = make_searcher( _config.search, _program, target );

    init_program();
}

void Executor::reset()
{
    _states.observe( nullptr );
    _queries.observe( nullptr );
    _trace.reset();
    _search.reset();
    _output.reset();
    _analysis.reset( _config.analysis, _config.output.generate_tests );
    _states.reset();
    _stats = {};
}

void Executor::init_program()
{
    _program.entry();

    exec::State &initial = _states.create( _memory.initial() );
    try
    {
        init_program( initial );
    }
    catch ( const exc::Unsupported &error )
    {
        fail( initial, mem::Unsupported( error.what() ), _ctx.bool_val( true ) );
        throw EXEC_ERROR( "program initialization: ", error.what() );
    }
    catch ( const smt::Unsupported &error )
    {
        fail( initial, mem::Unsupported( error.what() ), _ctx.bool_val( true ) );
        throw EXEC_ERROR( "program initialization: ", error.what() );
    }
    catch ( const smt::BackendFailure &error )
    {
        fail( initial, mem::SolverFailure( error.what() ), _ctx.bool_val( true ) );
        throw EXEC_ERROR( "program initialization: ", error.what() );
    }
}

template< typename T >
T Executor::setup_result( MemoryOutcomes< T > arms )
{
    ASSERT( !arms.empty(), "setup memory operation has no feasible outcome" );

    ASSERT( arms.size() == 1, "setup memory operation must have one outcome" );
    auto &arm = arms.front();
    if ( !arm.result.has_value() )
    {
        const auto reason = arm.result.error().reason();

        fail( *arm.state, std::move( arm.result.error() ), std::move( arm.guard ) );
        throw EXEC_ERROR( "memory setup: ", reason );
    }

    return std::move( arm.result.value() );
}

Expr Executor::allocate( State &state, const mem::AllocRequest &request )
{
    return setup_result( _memory.allocate( state, request ) ).base;
}

void Executor::store( State &state, const Expr &address, u64 bytes, const Expr &value )
{
    setup_result( _memory.store( state, address, bytes, value ) );
}

void Executor::init_program( State &initial )
{
    for ( const auto &constant : _program.constants() )
    {
        const auto size = extent( constant.num_bytes() );
        const auto address = allocate( initial,
            mem::AllocRequest{ .size = size,
                .duration = mem::StorageDuration::Global } );

        initial.constants.push_back( address );

        for ( u64 i = 0; i < constant.num_bytes(); ++i )
        {
            const auto offset = _ctx.bv_val( i, _memory.layout().ptr_bits );
            store( initial, address + offset, 1,
                _ctx.bv_val( constant.bytes()[ i ], 8 ) );
        }
    }

    for ( const auto &variable : _program.statics() )
    {
        const auto size = extent( variable.num_bytes() );
        const auto address = allocate( initial,
            mem::AllocRequest{ .size = size,
                .duration = mem::StorageDuration::Global } );

        initial.statics.push_back( address );
    }

    enter( initial, _program.initial_index(), {}, initial.new_scope() );

    _search->start( initial );
    if ( _trace )
        _trace->enqueued( initial, _search->size() );
    record_pending();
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

    return allocate( state, request );
}

std::vector< Expr > Executor::init_entry( State &state, mem::ScopeId scope )
{
    const auto &params = _program.entry().parameters();
    if ( params.empty() )
        return std::vector< Expr >{};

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
        store( state, argv, ptr_bytes,
            _memory.null_ptr() );

        args.push_back( _ctx.bv_zero( 32 ) );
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

    for ( u64 i = 0; i < args.size(); ++i )
    {
        if ( !args[ i ].is_bv() || args[ i ].width()
                != function.parameters()[ i ].num_bytes() * 8 )
            throw UNSUPPORTED( "function argument width" );
    }

    auto bindings = make_ref< FrameBindings >();
    bindings->reserve( function.parameters().size(), function.local_variables().size() );

    const auto params = function.parameters().size();
    const auto slots = params + function.local_variables().size();
    bool batched = false;

    if ( slots >= 8 && state.path_cond.known_feasible() )
    {
        std::vector< u64 > sizes;
        sizes.reserve( slots );
        for ( const auto &param : function.parameters() )
            sizes.push_back( param.num_bytes() );
        for ( const auto &local : function.local_variables() )
            sizes.push_back( local.num_bytes() );

        auto anchor = _ctx.bv_zero( _memory.layout().ptr_bits );
        std::vector< u64 > bases;
        batched = _memory.allocate_stack_batch( state, scope, sizes, bases );
        if ( batched )
            bindings->bind_concrete( std::move( bases ), params, std::move( anchor ) );
    }

    if ( !batched )
    {
        for ( const auto &param : function.parameters() )
            bindings->add_parameter( allocate_stack( state, param.num_bytes(), scope ) );

        for ( const auto &local : function.local_variables() )
            bindings->add_local( allocate_stack( state, local.num_bytes(), scope ) );
    }

    for ( u64 i = 0; i < args.size(); ++i )
    {
        store( state, bindings->parameter_address( i ),
            function.parameters()[ i ].num_bytes(), args[ i ] );
    }

    state.frames.push_back( Frame{
        .loc = { .func = function_index }, .scope = scope,
        .bindings = std::move( bindings )
    } );
}

void Executor::record_pending()
{
    if constexpr ( Statistics::enabled )
    {
        _stats.exec.max_pending_states = std::max(
            _stats.exec.max_pending_states, _search->size() );
    }
}

void Executor::update_search( const State &state, view< State * > successors )
{
    _search->update( state, successors );
    record_pending();
    if ( _trace )
    {
        for ( const auto *successor : successors )
            _trace->enqueued( *successor, _search->size() );
    }
}

void Executor::execute()
{
    while ( !_analysis.coverage_hit() && !_search->empty() )
    {
        _states.release_terminal_payloads();

        State &state = _search->take();
        if ( _trace )
            _trace->selected( state, _search->size() );

        if ( state.status() != State::Status::Running )
            continue;

        if ( state.external )
        {
            attempt( state, [ & ] { external_step( state ); } );
            continue;
        }

        for ( auto &[ child, result ] : _eval.step( state ) )
        {
            attempt( *child, [ & ]()
                { handle_result( *child, std::move( result ) ); } );

            if ( _analysis.coverage_hit() )
                break;
        }
    }

    _states.release_terminal_payloads();
}

void Executor::handle_result( State &state, eval::Result &&result )
{
    ASSERT( state.status() == State::Status::Running,
        "cannot execute a terminal state" );

    auto step = [ &state, this ]( auto &&step )
    {
        handle( state, std::forward< decltype( step ) >( step ) );
    };

    std::visit( std::move( step ), std::move( result ) );
}

void Executor::handle( State &state, eval::GuardedError &&error )
{
    fail( state, std::move( error.error ), std::move( error.guard ) );
}

void Executor::handle( State &state, eval::Advance && )
{
    ASSERT( !state.frames.empty(), "cannot advance without a frame" );
    ++state.frame().loc.instr;

    State *successors[] = { &state };
    update_search( state, successors );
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
        if ( state.status() != State::Status::Running )
            return;

        State *successors[] = { &state };
        update_search( state, successors );

        return;
    }

    _states.set_status( state, State::Status::Completed );
    update_search( state, {} );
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
    update_search( state, successors );
}

void Executor::handle( State &state, eval::Branch &&branch )
{
    if ( _config.fold_branches && fold_branch( state, branch ) )
        return;

    BranchTransitions transitions( _states, _queries );
    const auto arms = transitions.apply( state, branch );

    if ( arms.empty() )
    {
        update_search( state, {} );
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
        update_search( state, successors );
}

void Executor::handle( State &state, eval::Call &&call )
{
    const auto &function = _program.function( call.function );

    if ( !_analysis.covers_call( function.name() ) )
    {
        if ( !function.is_external() )
        {
            enter( state, call.function, call.args, state.new_scope() );

            State *successors[] = { &state };
            update_search( state, successors );
            return;
        }

        return external_call( state, call );
    }

    const auto feasible = _queries.may_be_true(
        _ctx.bool_val( true ), state.path_cond.constraints() );

    if ( feasible.is_failure() )
    {
        fail( state, to_incomplete( feasible.failure() ), _ctx.bool_val( true ) );
        return;
    }

    if ( !feasible.has_value() || !feasible.value() )
    {
        _states.set_status( state, State::Status::Infeasible );
        update_search( state, {} );
        return;
    }

    _analysis.cover( CoverageHit{ state.id, call.function, state.frame().loc } );
    _states.set_status( state, State::Status::Covered );

    if ( _analysis.generation().requested )
        generate_test( state );

    update_search( state, {} );
}

void Executor::generate_test( const State &state )
{
    try
    {
        const auto path = state.path_cond.constraints();
        std::vector< const InputEvent * > inputs;
        std::vector< Expr > terms;
        for ( const auto &event : state.inputs )
        {
            if ( event.is_opaque_result() )
            {
                if ( !opaque_result_independent( _ctx, _queries, path, event.value ) )
                    throw EXEC_ERROR( "testcase cannot replay ", event.unsupported );

                continue;
            }

            if ( !event.unsupported.empty() )
                throw EXEC_ERROR( "testcase cannot replay ", event.unsupported );
            if ( !event.type || !input_info( *event.type, _memory.layout().ptr_bits ).replayable )
                throw EXEC_ERROR( "testcase contains a non-replayable input effect" );

            inputs.push_back( &event );
            terms.push_back( event.value );
        }

        std::vector< Expr > replay_path;

        for ( const auto *input : inputs )
        {
            const auto &event = *input;
            const auto nan = replay_nan_bits( *event.type );
            if ( !nan )
                continue;

            if ( replay_path.empty() )
                replay_path.assign( path.begin(), path.end() );

            const auto sort = event.width == 32
                ? _ctx.fp_sort( 8, 24 )
                : _ctx.fp_sort( 11, 53 );
            replay_path.push_back( !fp_is_nan( fp_from_bits( event.value, sort ) )
                || event.value == _ctx.bv_val( *nan, event.width ) );
        }
        const auto values = _queries.get_values( terms,
            replay_path.empty() ? path : view< Expr >( replay_path ) );

        if ( values.is_failure() )
            throw EXEC_ERROR( "cannot extract testcase: ", values.failure().reason );

        if ( !values.has_value() && !replay_path.empty() )
        {
            throw EXEC_ERROR( "no TestCoCa-representable floating-point"
                " inputs on the covered path" );
        }

        ASSERT( values.has_value(),
            "testcase extraction returned UNSAT for a confirmed satisfiable path" );

        ASSERT( values.value().size() == inputs.size(),
            "model returned the wrong number of testcase inputs" );

        ConcreteTestCase test_case;
        for ( std::size_t i = 0; i < inputs.size(); ++i )
        {
            const auto &value = values.value()[ i ];
            const auto &event = *inputs[ i ];
            const auto info = input_info( *event.type, _memory.layout().ptr_bits );
            ASSERT( event.width == info.width && value.is_bv()
                && value.width() == event.width && value.is_numeral(),
                "model returned a testcase input with the wrong sort" );

            const auto low = event.width <= 64
                ? value.numeral_u64()
                : value.extract( 63, 0 ).simplify().numeral_u64();
            const auto high = event.width <= 64
                ? opt< u64 >{ 0 }
                : value.extract( event.width - 1, 64 ).simplify().numeral_u64();
            ASSERT( low && high, "model did not return a concrete testcase input" );

            test_case.inputs.push_back( { *event.type, event.width, *low, *high } );
        }

        auto &gen_test = _analysis.generated( std::move( test_case ) );
        _analysis.published( _output->publish( gen_test.concrete ) );
    }
    catch ( const std::exception &error )
    {
        _analysis.generation_failed( error.what() );
        throw;
    }
}

} // namespace sala::sym::exec
