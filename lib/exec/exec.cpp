#include "exec/exec.hpp"

#include "search/search.hpp"


namespace sala::sym
{

Executor::Executor( const Program &program, const ExecConfig &config )
    : _program( program )
    , _config( config )
    , _smt( config.solver.provider )
    , _ctx( _smt.terms() )
    , _memory( make_memory( program, config, _ctx ) )
{}

RunResult Executor::run()
{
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
    exec::State &initial = _states.create( *_memory );
}

} // namespace sala::sym
