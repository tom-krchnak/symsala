#include "exec/exec.hpp"

#include "search/search.hpp"


namespace sala::sym::exec
{

Executor::Executor( const Program &program, const ExecConfig &config )
    : _program( program )
    , _config( config )
    , _smt( _config.solver.provider )
    , _ctx( _smt.terms() )
    , _memory( _program, _config, _ctx )
    , _eval( _program, _memory )
{}

RunResult Executor::run()
{
    reset();
    init();

    execute();

    return RunResult::Incomplete;
}


void Executor::init()
{
    _search = make_searcher( _config.search );
    init_program();
}

void Executor::reset()
{

}

void Executor::init_program()
{
    exec::State &initial = _states.create( _memory.initial() );

    for ( const auto &constant : _program.constants() )
    {
        const auto size = _ctx.bv_val( constant.num_bytes(), _memory.layout().ptr_bits );
        const auto address = _memory.allocate( initial,
            AllocRequest{ .size = size, .duration = StorageDuration::Global } );

        initial.constants.push_back( address );

        for ( u64 i = 0; i < constant.num_bytes(); ++i )
        {
            const auto offset = _ctx.bv_val( i, _memory.layout().ptr_bits );
            _memory.store( initial, _ctx.make( Expr::Op::Add, address, offset ), 1,
                _ctx.bv_val( constant.bytes()[ i ], 8 ) );
        }
    }
}

void Executor::execute()
{
    while ( !_search->empty() )
    {
        State &state = _search->take();

        auto result = _eval.step( state );
        handle_result( state, std::move( result ) );
    }
}

void Executor::handle_result( State &state, instr::Result &&result )
{
    auto step = [ &state, this ]( auto &&step )
    {
        handle( state, std::forward< decltype( step ) >( step ) );
    };

    std::visit( std::move( step ), std::move( result ) );
}

void Executor::handle( State &state, instr::Advance && )
{
    ASSERT( !state.frames.empty(), "cannot advance without a frame" );
    ++state.frame().instruction;

    State *successors[] = { &state };
    _search->update( state, successors );
}

void Executor::handle( State &state, instr::Return && )
{
    ASSERT( !state.frames.empty(), "cannot return without a frame" );
    _memory.retire_frame( state );
    state.frames.pop_back();

    if ( state.frames.empty() )
        _search->update( state, {} );
    else
        handle( state, instr::Advance{} );
}

void Executor::handle( State &state, instr::Halt && )
{
    _search->update( state, {} );
}

void Executor::handle( State &state, instr::Jump &&jump )
{
    ASSERT( !state.frames.empty(), "cannot jump without a frame" );

    auto &func = _program.functions().at( state.frame().function );
    auto block_count = func.basic_blocks().size();
    ASSERT( jump.block < block_count, "jump target is out of bounds" );

    state.frame().block = jump.block;
    state.frame().instruction = 0;

    State *successors[] = { &state };
    _search->update( state, successors );
}

void Executor::handle( State &state, instr::Branch &&branch )
{
    ASSERT( branch.condition.valid() && branch.condition.is_bool(),
        "branch condition must be a Boolean expression" );
    ASSERT( branch.condition.is_true() || branch.condition.is_false(),
        "symbolic branches are not implemented" );

    handle( state, instr::Jump{ branch.condition.is_true()
        ? branch.true_block : branch.false_block } );
}

void Executor::handle( State &, instr::Call && )
{
    ASSERT( false, "function calls are not implemented" );
}

} // namespace sala::sym::exec
